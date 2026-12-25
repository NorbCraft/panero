/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromarkdownview.h"
#include "paneromarkdown.h"
#include "panerowork.h"

#include "../FileSystem/paneroslowpaths.h"

#include <KLocalizedString>

#include <QApplication>
#include <QCache>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImageReader>
#include <QPainter>
#include <QPointer>
#include <QScrollBar>
#include <QTextFrame>
#include <QTextTable>
#include <QThreadPool>
#include <QToolTip>
#include <QtConcurrent/QtConcurrentRun>

namespace
{
constexpr int DirectSize = 8 * 1024; ///< formatted at once; longer texts on a worker

/// The decoded pictures of all views: a text shown again after each change does not read
/// them again. The cost is in KB.
QCache<QString, QImage> &pictures()
{
    static QCache<QString, QImage> cache(96 * 1024);
    return cache;
}

/// A few at a time: a decoded camera photo takes about 100 MB.
QThreadPool *decoders()
{
    static QThreadPool *pool = []() {
        auto *made = new QThreadPool(qApp);
        made->setMaxThreadCount(3);
        return made;
    }();
    return pool;
}

QImage decode(const QString &path, const QSize &scaled)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    if (scaled.isValid())
        reader.setScaledSize(scaled);
    return reader.read();
}
}

PaneroMarkdownView::PaneroMarkdownView(QWidget *parent)
    : QTextBrowser(parent)
{
    setOpenLinks(false);
    setOpenExternalLinks(false);
    setFrameShape(QFrame::NoFrame);
    document()->setDocumentMargin(Margin);
    connect(this, &QTextBrowser::anchorClicked, this, &PaneroMarkdownView::openLink);
}

/// The formatted text, made apart from the view: in a view that shows it, Qt needs about
/// thirty times as long. With many tables the time still grows with their square, so it is
/// made on a worker.
QTextDocument *PaneroMarkdownView::format(const QString &markdown, const QFont &font, const QColor &line)
{
    auto *made = new QTextDocument;
    made->setUndoRedoEnabled(false);
    made->setDefaultFont(font);
    made->setDocumentMargin(Margin);
    made->setMarkdown(markdown, QTextDocument::MarkdownDialectGitHub);
    // tables: one thin line between cells instead of Qt's double borders
    for (QTextFrame::iterator it = made->rootFrame()->begin(); !it.atEnd(); ++it) {
        if (auto *table = qobject_cast<QTextTable *>(it.currentFrame())) {
            QTextTableFormat format = table->format();
            format.setBorderCollapse(true);
            format.setBorder(1);
            format.setBorderBrush(line);
            format.setCellPadding(5);
            format.setCellSpacing(0);
            table->setFormat(format);
        }
    }
    return made;
}

void PaneroMarkdownView::showMarkdown(const QString &markdown, const QString &baseDir)
{
    const quint64 generation = ++m_generation;
    const QColor line = palette().color(QPalette::Mid);
    if (markdown.size() <= DirectSize) {
        showDocument(format(markdown, font(), line), baseDir);
        return;
    }
    if (m_baseDir != baseDir) // another file: not the one from before while this one is made
        document()->clear();
    auto *watcher = new QFutureWatcher<QTextDocument *>(this);
    connect(watcher, &QFutureWatcher<QTextDocument *>::finished, this, [this, watcher, generation, baseDir]() {
        watcher->deleteLater();
        QTextDocument *made = watcher->result();
        if (generation == m_generation)
            showDocument(made, baseDir);
        else
            delete made; // another text came meanwhile
    });
    QThread *here = thread();
    const QFont font = this->font();
    watcher->setFuture(QtConcurrent::run([markdown, line, here, font]() {
        QTextDocument *made = format(markdown, font, line);
        made->moveToThread(here);
        return made;
    }));
}

void PaneroMarkdownView::showDocument(QTextDocument *made, const QString &baseDir)
{
    m_baseDir = baseDir;
    const QPointer<QTextDocument> before = document();
    made->setParent(this); // it asks its parent for the pictures (loadResource)
    setDocument(made); // (deletes the view's own first one)
    if (before)
        before->deleteLater();
    moveCursor(QTextCursor::Start);
    Q_EMIT shown();
}

QVariant PaneroMarkdownView::loadResource(int type, const QUrl &name)
{
    // nothing but local images: no web, no style sheets, no other files
    if (type != QTextDocument::ImageResource)
        return QVariant();
    const QString path = PaneroMarkdown::localPath(m_baseDir, name);
    // a picture that is not shown leaves a label instead of Qt's broken-image icon
    if (path.isEmpty())
        return placeholder(i18nc("@info a picture in a Markdown file", "Picture from the web, not loaded: %1", name.host().isEmpty() ? name.toString() : name.host()));
    if (PaneroSlowPaths::isSlowPath(path))
        return placeholder(i18nc("@info a picture in a Markdown file", "Picture on a cloud or network drive, not loaded: %1", QFileInfo(path).fileName()));
    const QFileInfo info(path);
    if (!info.isFile())
        return placeholder(i18nc("@info a picture in a Markdown file", "Picture not found: %1", info.fileName()));
    if (info.size() > 40 * 1024 * 1024)
        return placeholder(i18nc("@info a picture in a Markdown file", "Picture too large to show here: %1", info.fileName()));
    QImageReader reader(path);
    // a picture is never wider than the pane; one taken upright is turned after it is made smaller
    const QSize size = reader.size();
    const bool turned = reader.transformation() & QImageIOHandler::TransformationRotate90;
    const int width = turned ? size.height() : size.width();
    const int widest = qBound(64, viewport()->width() - 2 * Margin - 4, 1200);
    QSize scaled;
    if (width > widest)
        scaled = QSize(qMax(1, qRound(double(size.width()) * widest / width)), qMax(1, qRound(double(size.height()) * widest / width)));
    const QString key = QStringLiteral("%1|%2|%3|%4").arg(info.lastModified().toMSecsSinceEpoch()).arg(info.size()).arg(scaled.width()).arg(path);
    if (const QImage *known = pictures().object(key))
        return *known;
    // decoded on a worker: a space of its size until then
    if (!m_decoding.contains(key)) {
        m_decoding.insert(key);
        auto *watcher = new QFutureWatcher<QImage>(this);
        connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, key, name, path]() {
            watcher->deleteLater();
            m_decoding.remove(key);
            QImage image = watcher->result();
            if (image.isNull())
                image = placeholder(i18nc("@info a picture in a Markdown file", "Picture cannot be read: %1", QFileInfo(path).fileName()));
            else
                pictures().insert(key, new QImage(image), qMax(1, int(image.sizeInBytes() / 1024)));
            if (PaneroMarkdown::localPath(m_baseDir, name) != path)
                return; // another text is shown
            document()->addResource(QTextDocument::ImageResource, name, image);
            const int place = verticalScrollBar()->value();
            document()->markContentsDirty(0, document()->characterCount());
            verticalScrollBar()->setValue(place);
        });
        watcher->setFuture(QtConcurrent::run(decoders(), [path, scaled]() {
            return decode(path, scaled);
        }));
    }
    QSize space = scaled.isValid() ? scaled : size;
    if (turned)
        space.transpose();
    QImage empty(space.isEmpty() ? QSize(64, 64) : space, QImage::Format_ARGB32_Premultiplied);
    empty.fill(palette().color(QPalette::AlternateBase));
    return empty;
}

QImage PaneroMarkdownView::placeholder(const QString &text) const
{
    const QFontMetrics metrics(font());
    const qreal ratio = devicePixelRatioF();
    const int widest = qMax(120, viewport()->width() - 2 * Margin - 4);
    const QString shown = metrics.elidedText(text, Qt::ElideMiddle, widest - 24);
    const QSize size(qMin(widest, metrics.horizontalAdvance(shown) + 24), metrics.height() + 12);
    QImage image(size * ratio, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(palette().color(QPalette::Mid), 1));
    painter.setBrush(palette().color(QPalette::AlternateBase));
    painter.drawRoundedRect(QRectF(0.5, 0.5, size.width() - 1, size.height() - 1), 5, 5);
    painter.setFont(font());
    painter.setPen(palette().color(QPalette::Disabled, QPalette::Text));
    painter.drawText(QRect(QPoint(0, 0), size), Qt::AlignCenter, shown);
    return image;
}

void PaneroMarkdownView::openLink(const QUrl &url)
{
    if (url.scheme().isEmpty() && url.path().isEmpty() && url.hasFragment()) {
        scrollToAnchor(url.fragment());
        return;
    }
    const QString scheme = url.scheme();
    if (scheme == QLatin1String("http") || scheme == QLatin1String("https") || scheme == QLatin1String("mailto")) {
        QDesktopServices::openUrl(url);
        return;
    }
    const QString path = PaneroMarkdown::localPath(m_baseDir, url);
    if (path.isEmpty()) {
        sayAtPointer(i18n("Panero does not open this kind of link: %1", url.toDisplayString()));
        return;
    }
    // (on a worker: the file may be on a drive that answers late)
    PaneroWork::run(this, [path]() { return QFileInfo::exists(path); }, [this, path](bool there) {
        if (there)
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        else
            sayAtPointer(i18n("“%1” is not there.", path));
    });
}

void PaneroMarkdownView::sayAtPointer(const QString &text)
{
    QPoint at = QCursor::pos();
    if (!viewport()->rect().contains(viewport()->mapFromGlobal(at)))
        at = viewport()->mapToGlobal(viewport()->rect().center()); // Tab and Enter
    QToolTip::showText(at, QStringLiteral("<qt>%1</qt>").arg(text.toHtmlEscaped()), viewport(), QRect(), 6000);
}

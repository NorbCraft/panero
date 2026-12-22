/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromarkdownview.h"
#include "paneromarkdown.h"

#include "../FileSystem/paneroslowpaths.h"

#include <KLocalizedString>

#include <QDesktopServices>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QTextFrame>
#include <QTextTable>

PaneroMarkdownView::PaneroMarkdownView(QWidget *parent)
    : QTextBrowser(parent)
{
    setOpenLinks(false);
    setOpenExternalLinks(false);
    setFrameShape(QFrame::NoFrame);
    document()->setDocumentMargin(14);
    connect(this, &QTextBrowser::anchorClicked, this, &PaneroMarkdownView::openLink);
}

void PaneroMarkdownView::showMarkdown(const QString &markdown, const QString &baseDir)
{
    m_baseDir = baseDir;
    document()->setMarkdown(markdown, QTextDocument::MarkdownDialectGitHub);
    // tables: one thin line between cells instead of Qt's double borders
    const QColor line = palette().color(QPalette::Mid);
    for (QTextFrame::iterator it = document()->rootFrame()->begin(); !it.atEnd(); ++it) {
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
    moveCursor(QTextCursor::Start);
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
    reader.setAutoTransform(true);
    // a picture is never wider than the pane
    const QSize size = reader.size();
    const int widest = qBound(64, viewport()->width() - 2 * int(document()->documentMargin()) - 4, 1200);
    if (size.width() > widest)
        reader.setScaledSize(QSize(widest, qMax(1, size.height() * widest / size.width())));
    const QImage image = reader.read();
    if (image.isNull())
        return placeholder(i18nc("@info a picture in a Markdown file", "Picture cannot be read: %1", info.fileName()));
    return image;
}

QImage PaneroMarkdownView::placeholder(const QString &text) const
{
    const QFontMetrics metrics(font());
    const qreal ratio = devicePixelRatioF();
    const int widest = qMax(120, viewport()->width() - 2 * int(document()->documentMargin()) - 4);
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
    if (!path.isEmpty() && QFileInfo::exists(path))
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

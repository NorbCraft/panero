/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroquickviewwidgets.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QImageReader>
#include <QKeyEvent>
#include <QPainter>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextBlock>
#include <QTextFrame>
#include <QTextTable>

#include <KI18n/KLocalizedString>

#include "../FileSystem/paneroslowpaths.h"
#include "paneroquickviewdata.h"

#include <algorithm>
#include <limits>

// ---------------------------------------------------------------- PDF

namespace
{
constexpr int PdfPageGap = 8;

QSize pdfDisplaySize(const QSizeF &points, int width)
{
    const QSizeF bounds(width, 32768);
    return points.scaled(bounds, Qt::KeepAspectRatio).toSize().expandedTo(QSize(1, 1));
}
}

QuickPdfView::QuickPdfView(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setAccessibleName(i18n("PDF document"));
}

void QuickPdfView::setDocument(const QVector<QSizeF> &sizes, const QImage &firstPage)
{
    m_sizes = sizes;
    m_offsets.clear();
    m_images.clear();
    m_failedPages.clear();
    m_loading = -1;
    verticalScrollBar()->setValue(0);
    if (!firstPage.isNull())
        setPageImage(0, firstPage);
    updateLayout();
}

void QuickPdfView::setPageImage(int index, const QImage &image)
{
    m_loading = -1;
    if (image.isNull())
        m_failedPages.insert(index);
    else
        m_images.insert(index, new QImage(image), qMax(1, int(image.sizeInBytes() / 1024)));
    viewport()->update();
}

int QuickPdfView::pageAt(qint64 offset) const
{
    if (m_sizes.isEmpty() || m_offsets.isEmpty())
        return 0;
    const auto next = std::upper_bound(m_offsets.cbegin(), m_offsets.cend(), offset);
    return qBound(0, int(next - m_offsets.cbegin()) - 1, m_sizes.size() - 1);
}

qint64 QuickPdfView::scrollOffset() const
{
    return qint64(verticalScrollBar()->value()) * m_scrollUnit;
}

int QuickPdfView::currentPage() const
{
    return pageAt(scrollOffset() + PdfPageGap);
}

void QuickPdfView::goToPage(int index)
{
    if (index >= 0 && index < m_sizes.size())
        verticalScrollBar()->setValue(int((m_offsets[index] - PdfPageGap + m_scrollUnit - 1) / m_scrollUnit));
}

void QuickPdfView::updateLayout()
{
    const int width = qMax(1, viewport()->width() - 2 * PdfPageGap);
    const int page = currentPage();
    const qint64 offsetInPage = m_offsets.isEmpty() ? 0 : scrollOffset() - m_offsets[page] + PdfPageGap;
    m_offsets.resize(m_sizes.size() + 1);
    m_offsets[0] = PdfPageGap;
    for (int i = 0; i < m_sizes.size(); ++i)
        m_offsets[i + 1] = m_offsets[i] + pdfDisplaySize(m_sizes[i], width).height() + PdfPageGap;
    auto *bar = verticalScrollBar();
    // Leave room to align the final page with the top even if it is short.
    const qint64 end = m_sizes.isEmpty() ? 0
        : qMax(m_offsets.last() - viewport()->height(), m_offsets[m_sizes.size() - 1] - PdfPageGap);
    m_scrollUnit = 1 + end / std::numeric_limits<int>::max();
    {
        const QSignalBlocker blocker(bar);
        bar->setRange(0, int((end + m_scrollUnit - 1) / m_scrollUnit));
        bar->setPageStep(qMax(1, int(viewport()->height() / m_scrollUnit)));
        bar->setSingleStep(qMax(1, int(40 / m_scrollUnit)));
        const qint64 pageOffset = qMin(offsetInPage, m_sizes.isEmpty() ? qint64(0) : m_offsets[page + 1] - m_offsets[page] - 1);
        bar->setValue(int(qBound(qint64(0), m_offsets[page] - PdfPageGap + pageOffset, end) / m_scrollUnit));
    }
    viewport()->update();
    emit pageChanged(currentPage());
}

void QuickPdfView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateLayout();
}

void QuickPdfView::scrollContentsBy(int, int)
{
    viewport()->update();
    emit pageChanged(currentPage());
}

void QuickPdfView::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Home || event->key() == Qt::Key_End) {
        auto *bar = verticalScrollBar();
        bar->setValue(event->key() == Qt::Key_Home ? bar->minimum() : bar->maximum());
        return;
    }
    QAbstractScrollArea::keyPressEvent(event);
}

void QuickPdfView::paintEvent(QPaintEvent *)
{
    QPainter painter(viewport());
    painter.fillRect(viewport()->rect(), palette().mid());
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const qint64 offset = scrollOffset();
    const int width = qMax(1, viewport()->width() - 2 * PdfPageGap);
    for (int i = pageAt(offset); i < m_sizes.size() && m_offsets[i] < offset + viewport()->height(); ++i) {
        const QSize size = pdfDisplaySize(m_sizes[i], width);
        const QRect rect(QPoint((viewport()->width() - size.width()) / 2, int(m_offsets[i] - offset)), size);
        if (const auto *image = m_images.object(i)) {
            painter.drawImage(rect, *image);
            continue;
        }
        const bool failed = m_failedPages.contains(i);
        painter.fillRect(rect, palette().base());
        painter.setPen(palette().text().color());
        painter.drawText(rect, Qt::AlignCenter, failed ? i18n("This page could not be read.") : i18n("Loading page %1…", i + 1));
        if (!failed && m_loading < 0) {
            m_loading = i;
            emit pageNeeded(i, qMax(1, qRound(size.width() * devicePixelRatioF())));
        }
    }
}

// ---------------------------------------------------------------- text

namespace
{
class LineNumbers : public QWidget
{
public:
    explicit LineNumbers(QuickTextView *view)
        : QWidget(view)
        , m_view(view)
    {
    }
    QSize sizeHint() const override
    {
        return QSize(m_view->lineNumberWidth(), 0);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        m_view->paintLineNumbers(event);
    }

private:
    QuickTextView *m_view;
};
} // namespace

QuickTextView::QuickTextView(QWidget *parent)
    : QPlainTextEdit(parent)
{
    setReadOnly(true);
    setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    setFrameShape(QFrame::NoFrame);
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    setLineWrapMode(QPlainTextEdit::NoWrap);
    m_numbers = new LineNumbers(this);
    connect(this, &QPlainTextEdit::blockCountChanged, this, &QuickTextView::updateMargins);
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &rect, int dy) {
        if (dy)
            m_numbers->scroll(0, dy);
        else
            m_numbers->update(0, rect.y(), m_numbers->width(), rect.height());
    });
    updateMargins();
}

int QuickTextView::lineNumberWidth() const
{
    int digits = 1;
    for (int max = qMax(1, blockCount()); max >= 10; max /= 10)
        ++digits;
    return 12 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * qMax(3, digits);
}

void QuickTextView::updateMargins()
{
    setViewportMargins(lineNumberWidth(), 0, 0, 0);
}

void QuickTextView::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    const QRect cr = contentsRect();
    m_numbers->setGeometry(QRect(cr.left(), cr.top(), lineNumberWidth(), cr.height()));
}

void QuickTextView::setThemeColors(const QColor &background, const QColor &text)
{
    QPalette pal = parentWidget() ? parentWidget()->palette() : palette();
    if (background.isValid() && background.alpha() > 0)
        pal.setColor(QPalette::Base, background);
    if (text.isValid() && text.alpha() > 0)
        pal.setColor(QPalette::Text, text);
    setPalette(pal);
}

void QuickTextView::paintLineNumbers(QPaintEvent *event)
{
    QPainter p(m_numbers);
    const QColor base = palette().color(QPalette::Base);
    p.fillRect(event->rect(), base.lightness() < 128 ? base.lighter(115) : base.darker(104));
    QColor numberColor = palette().color(QPalette::Text);
    numberColor.setAlphaF(0.45);
    p.setPen(numberColor);
    p.setFont(font());
    QTextBlock block = firstVisibleBlock();
    int number = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    const int width = m_numbers->width() - 6;
    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top())
            p.drawText(0, top, width, fontMetrics().height(), Qt::AlignRight, QString::number(number + 1));
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++number;
    }
}

// ---------------------------------------------------------------- Markdown

QuickMarkdownView::QuickMarkdownView(QWidget *parent)
    : QTextBrowser(parent)
{
    setOpenLinks(false);
    setOpenExternalLinks(false);
    setFrameShape(QFrame::NoFrame);
    document()->setDocumentMargin(14);
    connect(this, &QTextBrowser::anchorClicked, this, &QuickMarkdownView::openLink);
}

void QuickMarkdownView::showMarkdown(const QString &markdown, const QString &baseDir)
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

QVariant QuickMarkdownView::loadResource(int type, const QUrl &name)
{
    // nothing but local images: no web, no style sheets, no other files
    if (type != QTextDocument::ImageResource)
        return QVariant();
    const QString path = PaneroQuickViewData::markdownImagePath(m_baseDir, name);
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

QImage QuickMarkdownView::placeholder(const QString &text) const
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

void QuickMarkdownView::openLink(const QUrl &url)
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
    const QString path = PaneroQuickViewData::markdownImagePath(m_baseDir, url);
    if (!path.isEmpty() && QFileInfo::exists(path))
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

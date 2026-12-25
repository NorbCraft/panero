/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroquickviewwidgets.h"
#include "../ToolKit/paneroelidedlabel.h"

#include <QFontDatabase>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextBlock>

#include <KI18n/KLocalizedString>


#include <algorithm>
#include <cstdio>
#include <limits>

QuickHeaderText::QuickHeaderText(QWidget *parent)
    : QWidget(parent)
    , m_name(new PaneroElidedLabel(this, Qt::ElideMiddle))
    , m_details(new PaneroElidedLabel(this))
{
    QFont bold = m_name->font();
    bold.setBold(true);
    m_name->setFont(bold);
    m_details->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_details->setForegroundRole(QPalette::PlaceholderText);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void QuickHeaderText::setName(const QString &name, const QString &tip)
{
    m_name->setText(name);
    m_name->setToolTip(tip);
    arrange();
}

void QuickHeaderText::setDetails(const QString &details)
{
    m_details->setText(details);
    m_details->setToolTip(details);
    arrange();
}

QSize QuickHeaderText::sizeHint() const
{
    return {240, qMax(m_name->sizeHint().height(), m_details->sizeHint().height())};
}

QSize QuickHeaderText::minimumSizeHint() const
{
    return {60, sizeHint().height()};
}

void QuickHeaderText::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    arrange();
}

void QuickHeaderText::arrange()
{
    const int gap = 12;
    const int name = m_name->fontMetrics().horizontalAdvance(m_name->text()) + 2;
    const int details = m_details->text().isEmpty() ? 0 : m_details->fontMetrics().horizontalAdvance(m_details->text()) + 2;
    const int left = width() - name - (details > 0 ? gap : 0);
    const int given = qBound(0, qMax(left, width() * 2 / 5 - gap), details);
    m_details->setGeometry(width() - given, 0, given, height());
    m_name->setGeometry(0, 0, qMax(0, width() - given - (given > 0 ? gap : 0)), height());
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE") && isVisible() && !m_name->text().isEmpty())
        fprintf(stderr, "ui: quickview name=%d/%d details=%d/%d\n", m_name->width(), name, given, details);
}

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

void QuickTextView::setText(const QString &text, const QVector<int> &breaks)
{
    m_breaks = breaks;
    setPlainText(text);
}

int QuickTextView::fileLine(int block) const
{
    return block + 1 - int(std::upper_bound(m_breaks.begin(), m_breaks.end(), block) - m_breaks.begin());
}

QMimeData *QuickTextView::createMimeDataFromSelection() const
{
    if (m_breaks.isEmpty())
        return QPlainTextEdit::createMimeDataFromSelection();
    const QTextCursor selection = textCursor();
    QString text;
    for (QTextBlock block = document()->findBlock(selection.selectionStart()); block.isValid() && block.position() <= selection.selectionEnd(); block = block.next()) {
        const int from = qMax(0, selection.selectionStart() - block.position());
        const int to = qMin(block.length() - 1, selection.selectionEnd() - block.position());
        if (block.position() > selection.selectionStart() && !std::binary_search(m_breaks.begin(), m_breaks.end(), block.blockNumber()))
            text += QLatin1Char('\n');
        text += block.text().midRef(from, to - from);
    }
    auto *data = new QMimeData;
    data->setText(text);
    return data;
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
            p.drawText(0, top, width, fontMetrics().height(), Qt::AlignRight,
                       std::binary_search(m_breaks.begin(), m_breaks.end(), number) ? QString() : QString::number(fileLine(number)));
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++number;
    }
}


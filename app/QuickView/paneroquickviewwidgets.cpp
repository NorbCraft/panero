/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroquickviewwidgets.h"

#include <QFontDatabase>
#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>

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

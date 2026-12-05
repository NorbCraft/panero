/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroprintsheetview.h"

#include <KLocalizedString>

#include <QIcon>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <cmath>
#include <cstdio>

namespace
{
constexpr int padding = 24;
}

PaneroPrintSheetView::PaneroPrintSheetView(PaneroPrintLayout *layout, QWidget *parent)
    : QWidget(parent)
    , m_layout(layout)
{
    setMinimumSize(320, 360);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAccessibleName(i18n("Sheet preview"));
}

void PaneroPrintSheetView::setImages(const PaneroPrintRender::Images &images)
{
    m_images = images;
    update();
}

void PaneroPrintSheetView::setPreviewImage(int item, const QImage &image)
{
    m_images.byItem.insert(item, image);
    update();
}

void PaneroPrintSheetView::setSheet(int sheet)
{
    m_sheet = std::max(0, std::min(sheet, m_layout->sheets - 1));
    if (m_selected >= 0 && (m_selected >= m_layout->placements.size() || m_layout->placements[m_selected].sheet != m_sheet))
        m_selected = -1;
    update();
}

int PaneroPrintSheetView::selectedItem() const
{
    if (m_selected < 0 || m_selected >= m_layout->placements.size())
        return 0;
    return m_layout->placements[m_selected].item;
}

void PaneroPrintSheetView::selectItem(int item)
{
    m_selected = -1;
    for (int i = 0; i < m_layout->placements.size(); ++i) {
        const auto &p = m_layout->placements[i];
        if (p.item == item && (m_selected < 0 || p.sheet == m_sheet)) {
            m_selected = i;
            if (p.sheet == m_sheet)
                break;
        }
    }
    if (m_selected >= 0)
        m_sheet = m_layout->placements[m_selected].sheet;
    update();
}

QRectF PaneroPrintSheetView::widgetRect(int index) const
{
    if (index < 0 || index >= m_layout->placements.size())
        return QRectF();
    const QRectF mm = m_layout->rectMm(m_layout->placements[index]);
    return QRectF(origin() + mm.topLeft() * scale(), mm.size() * scale());
}

double PaneroPrintSheetView::scale() const
{
    const QSizeF paper = m_layout->paperMm();
    if (paper.isEmpty())
        return 1;
    return std::min((width() - 2 * padding) / paper.width(), (height() - 2 * padding) / paper.height());
}

QPointF PaneroPrintSheetView::origin() const
{
    const QSizeF paper = m_layout->paperMm() * scale();
    return QPointF((width() - paper.width()) / 2, (height() - paper.height()) / 2);
}

QPointF PaneroPrintSheetView::toMm(const QPointF &widget) const
{
    return (widget - origin()) / scale();
}

int PaneroPrintSheetView::placementAt(const QPointF &widget) const
{
    const QPointF mm = toMm(widget);
    // The one painted last (on top) wins.
    for (int i = m_layout->placements.size() - 1; i >= 0; --i)
        if (m_layout->placements[i].sheet == m_sheet && m_layout->rectMm(m_layout->placements[i]).contains(mm))
            return i;
    return -1;
}

void PaneroPrintSheetView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    // The viewer's canvas, a little darker so the white paper stands out.
    painter.fillRect(rect(), palette().color(QPalette::Window).darker(106));
    const double s = scale();
    const QPointF o = origin();
    const QSizeF paperMm = m_layout->paperMm();
    const QRectF paper(o, paperMm * s);

    // The paper with a soft shadow.
    for (int i = 1; i <= 4; ++i)
        painter.fillRect(paper.translated(0, i).adjusted(-i / 2.0, 0, i / 2.0, 0), QColor(0, 0, 0, 14));
    painter.fillRect(paper, Qt::white);

    painter.save();
    painter.translate(o);
    painter.scale(s, s);
    // What the printer cannot reach (or the margin), lightly shaded.
    const QRectF printable = m_layout->printableMm();
    QPainterPath outside;
    outside.addRect(QRectF(QPointF(0, 0), paperMm));
    outside.addRect(printable);
    outside.setFillRule(Qt::OddEvenFill);
    painter.fillPath(outside, QColor(0, 0, 0, 18));
    painter.setPen(QPen(QColor(0, 0, 0, 60), 0, Qt::DashLine));
    painter.drawRect(printable);

    PaneroPrintRender::paintSheet(painter, *m_layout, m_sheet, m_images);

    // Problems in red, the selection in the highlight colour, low
    // resolution with a warning mark.
    for (int i = 0; i < m_layout->placements.size(); ++i) {
        const auto &p = m_layout->placements[i];
        if (p.sheet != m_sheet)
            continue;
        const QRectF r = m_layout->rectMm(p);
        if (m_images.byItem.value(p.item).isNull()) {
            painter.fillRect(r, QColor(0, 0, 0, 25));
        }
        const PaneroPrintItem *item = m_layout->item(p.item);
        if (item && item->fit) {
            painter.setPen(QPen(QColor(0, 0, 0, 40), 0));
            painter.drawRect(r);
        }
        if (m_layout->problems(i) != PaneroPrintLayout::None) {
            painter.setPen(QPen(QColor(220, 40, 40), 2 / s));
            painter.drawRect(r);
        }
        if (i == m_selected) {
            painter.setPen(QPen(palette().color(QPalette::Highlight), 2 / s));
            painter.drawRect(r.adjusted(-1 / s, -1 / s, 1 / s, 1 / s));
        }
        if (item && item->ppi() > 0 && item->ppi() < PaneroPrintLayout::softPpi) {
            const double size = 18 / s;
            const QRectF badge(r.right() - size - 2 / s, r.top() + 2 / s, size, size);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 255, 255, 220));
            painter.drawEllipse(badge.adjusted(-1 / s, -1 / s, 1 / s, 1 / s));
            painter.drawPixmap(badge, QIcon::fromTheme(QStringLiteral("data-warning")).pixmap(QSize(18, 18) * devicePixelRatioF()),
                               QRectF());
        }
    }
    painter.restore();

    if (m_layout->placements.isEmpty()) {
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(paper, Qt::AlignCenter | Qt::TextWordWrap, i18n("Add photos with + in the strip below"));
    }
}

void PaneroPrintSheetView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    setFocus();
    const int at = placementAt(event->localPos());
    if (at != m_selected) {
        m_selected = at;
        update();
        Q_EMIT selectionChanged(selectedItem());
    }
    if (at < 0)
        return;
    m_dragging = true;
    m_pressMm = toMm(event->localPos());
    m_startTopLeft = m_layout->placements[at].topLeftMm;
    setCursor(Qt::SizeAllCursor);
}

void PaneroPrintSheetView::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging || m_selected < 0) {
        const int at = placementAt(event->localPos());
        setCursor(at >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        return;
    }
    const QPointF delta = toMm(event->localPos()) - m_pressMm;
    m_layout->move(m_selected, m_startTopLeft + delta, 6 / scale());
    update();
}

void PaneroPrintSheetView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_dragging)
        return;
    m_dragging = false;
    setCursor(Qt::PointingHandCursor);
    if (m_selected >= 0 && m_layout->placements[m_selected].topLeftMm != m_startTopLeft) {
        trace("moved");
        Q_EMIT moved();
    }
}

void PaneroPrintSheetView::mouseDoubleClickEvent(QMouseEvent *event)
{
    const int at = placementAt(event->localPos());
    if (at < 0)
        return;
    m_dragging = false;
    Q_EMIT cropRequested(m_layout->placements[at].item);
}

void PaneroPrintSheetView::trace(const char *what) const
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        return;
    QString text = QString::fromLatin1("ui: print %1 sheet=%2/%3 selected=%4").arg(QLatin1String(what)).arg(m_sheet + 1).arg(m_layout->sheets).arg(m_selected);
    if (m_selected >= 0 && m_selected < m_layout->placements.size()) {
        const auto &p = m_layout->placements[m_selected];
        const QRectF r = m_layout->rectMm(p);
        const PaneroPrintItem *item = m_layout->item(p.item);
        text += QString::fromLatin1(" rect=%1,%2,%3x%4 crop=%5,%6,%7x%8")
                    .arg(r.x(), 0, 'f', 1)
                    .arg(r.y(), 0, 'f', 1)
                    .arg(r.width(), 0, 'f', 1)
                    .arg(r.height(), 0, 'f', 1)
                    .arg(item->crop().x(), 0, 'f', 3)
                    .arg(item->crop().y(), 0, 'f', 3)
                    .arg(item->crop().width(), 0, 'f', 3)
                    .arg(item->crop().height(), 0, 'f', 3);
    }
    fprintf(stderr, "%s\n", qPrintable(text));
}

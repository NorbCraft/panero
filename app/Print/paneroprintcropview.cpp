/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroprintcropview.h"

#include <KLocalizedString>

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QWheelEvent>

#include <cmath>
#include <cstdio>

namespace
{
constexpr int sideRoom = 56; ///< the dimmed photo shows around the frame
constexpr int topRoom = 44; ///< the hint
constexpr int bottomRoom = 64; ///< the caption
}

PaneroPrintCropView::PaneroPrintCropView(PaneroPrintLayout *layout, QWidget *parent)
    : QWidget(parent)
    , m_layout(layout)
{
    setMinimumSize(320, 320);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(i18n("Crop for printing"));
    m_add = new QPushButton(QIcon::fromTheme(QStringLiteral("list-add")), i18n("Add to the Print"), this);
    m_add->setToolTip(i18n("Print this photo too"));
    m_add->hide();
    connect(m_add, &QPushButton::clicked, this, &PaneroPrintCropView::addRequested);
}

PaneroPrintItem *PaneroPrintCropView::current() const
{
    PaneroPrintItem *item = m_item ? m_layout->item(m_item) : nullptr;
    return item && !item->pixels.isEmpty() ? item : nullptr;
}

void PaneroPrintCropView::setPhoto(int item, const QImage &image)
{
    m_item = item;
    m_image = image;
    m_dragging = false;
    m_add->setVisible(item == 0 && !image.isNull());
    placeButton();
    update();
}

void PaneroPrintCropView::setCaption(const QString &caption)
{
    if (caption == m_caption)
        return;
    m_caption = caption;
    update();
}

QRectF PaneroPrintCropView::frameRect() const
{
    const QRectF area = QRectF(rect()).adjusted(sideRoom, topRoom, -sideRoom, -bottomRoom);
    const PaneroPrintItem *item = current();
    if (area.isEmpty())
        return QRectF();
    if (!item) {
        // A photo that is not in the print: the photo itself, fitted.
        if (m_image.isNull())
            return QRectF();
        const QSizeF size = QSizeF(m_image.size()).scaled(area.size(), Qt::KeepAspectRatio);
        return QRectF(area.center() - QPointF(size.width() / 2, size.height() / 2), size);
    }
    const QSizeF size = item->frameMm().scaled(area.size(), Qt::KeepAspectRatio);
    return QRectF(area.center() - QPointF(size.width() / 2, size.height() / 2), size);
}

QRectF PaneroPrintCropView::photoRect() const
{
    const QRectF frame = frameRect();
    const PaneroPrintItem *item = current();
    if (!item)
        return frame;
    if (item->fit) {
        const QRectF inside = item->imageRectMm();
        const double k = frame.width() / item->frameMm().width();
        return QRectF(frame.topLeft() + inside.topLeft() * k, inside.size() * k);
    }
    const QRectF c = item->crop();
    const double w = frame.width() / c.width();
    const double h = frame.height() / c.height();
    return QRectF(frame.left() - c.x() * w, frame.top() - c.y() * h, w, h);
}

void PaneroPrintCropView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QColor canvas = palette().color(QPalette::Window).darker(106);
    painter.fillRect(rect(), canvas);
    const QRectF frame = frameRect();
    const PaneroPrintItem *item = current();

    if (m_image.isNull() || frame.isEmpty()) {
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(rect(), Qt::AlignCenter, m_item ? i18n("Reading the photo…") : QString());
        return;
    }

    // Only the visible part of the photo is scaled (it can be zoomed 8×).
    const QRectF photo = photoRect();
    if (item && item->fit)
        painter.fillRect(frame, Qt::white);
    const QRectF visible = photo.intersected(QRectF(rect()));
    if (!visible.isEmpty()) {
        const double sx = m_image.width() / photo.width();
        const double sy = m_image.height() / photo.height();
        const QRectF source((visible.left() - photo.left()) * sx, (visible.top() - photo.top()) * sy, visible.width() * sx,
                            visible.height() * sy);
        painter.drawImage(visible, m_image, source);
    }

    if (!item) {
        // Not in the print: the photo dimmed, with the Add button.
        painter.fillRect(frame, QColor(0, 0, 0, 90));
        painter.setPen(Qt::white);
        QFont font = painter.font();
        font.setBold(true);
        painter.setFont(font);
        painter.drawText(QRectF(frame.left(), frame.center().y() - 40, frame.width(), 30), Qt::AlignCenter, i18n("Not in the print"));
        return;
    }

    // The rest of the photo dimmed around the frame, as in the editor's crop.
    QPainterPath outside;
    outside.addRect(photo.intersected(QRectF(rect())));
    outside.addRect(frame);
    outside.setFillRule(Qt::OddEvenFill);
    painter.fillPath(outside, QColor(0, 0, 0, 150));

    // Thirds, the frame and its corners (as the editor's crop).
    painter.setPen(QPen(QColor(255, 255, 255, 110), 1));
    for (int i = 1; i < 3; ++i) {
        const double x = frame.left() + frame.width() * i / 3;
        const double y = frame.top() + frame.height() * i / 3;
        painter.drawLine(QPointF(x, frame.top()), QPointF(x, frame.bottom()));
        painter.drawLine(QPointF(frame.left(), y), QPointF(frame.right(), y));
    }
    painter.setPen(QPen(QColor(0, 0, 0, 60), 3));
    painter.drawRect(frame.adjusted(-1.5, -1.5, 1.5, 1.5));
    painter.setPen(QPen(Qt::white, 1.5));
    painter.drawRect(frame);
    const double corner = 16;
    painter.setPen(QPen(Qt::white, 4, Qt::SolidLine, Qt::SquareCap));
    const QRectF f = frame.adjusted(-2, -2, 2, 2);
    painter.drawPolyline(QVector<QPointF>{f.topLeft() + QPointF(0, corner), f.topLeft(), f.topLeft() + QPointF(corner, 0)});
    painter.drawPolyline(QVector<QPointF>{f.topRight() - QPointF(corner, 0), f.topRight(), f.topRight() + QPointF(0, corner)});
    painter.drawPolyline(QVector<QPointF>{f.bottomLeft() - QPointF(0, corner), f.bottomLeft(), f.bottomLeft() + QPointF(corner, 0)});
    painter.drawPolyline(QVector<QPointF>{f.bottomRight() - QPointF(corner, 0), f.bottomRight(), f.bottomRight() - QPointF(0, corner)});

    // The hint above, the caption in a pill below.
    const QColor text = palette().color(QPalette::Text);
    painter.setPen(text);
    painter.setOpacity(0.7);
    painter.drawText(QRectF(0, 0, width(), topRoom), Qt::AlignCenter,
                     item->fit ? i18n("The whole photo fits in the frame, with white edges")
                               : i18n("Drag the photo to place it · scroll to zoom · double-click to reset"));
    painter.setOpacity(1);
    if (!m_caption.isEmpty()) {
        const QFontMetricsF metrics(font());
        const double w = metrics.horizontalAdvance(m_caption) + 28;
        const QRectF pill(width() / 2.0 - w / 2, frame.bottom() + (bottomRoom - 30) / 2.0 + 2, w, 30);
        painter.setPen(Qt::NoPen);
        painter.setBrush(palette().color(QPalette::Window));
        painter.drawRoundedRect(pill, 15, 15);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(pill, Qt::AlignCenter, m_caption);
    }
}

void PaneroPrintCropView::mousePressEvent(QMouseEvent *event)
{
    PaneroPrintItem *item = current();
    if (event->button() != Qt::LeftButton || !item || item->fit)
        return;
    setFocus();
    m_dragging = true;
    m_pressPos = event->localPos();
    m_startCentre = item->crop().center();
    setCursor(Qt::ClosedHandCursor);
}

void PaneroPrintCropView::mouseMoveEvent(QMouseEvent *event)
{
    PaneroPrintItem *item = current();
    if (!item || item->fit) {
        unsetCursor();
        return;
    }
    if (!m_dragging) {
        setCursor(Qt::OpenHandCursor);
        return;
    }
    // Dragging the photo moves the crop the other way, in units of the photo.
    const QRectF photo = photoRect();
    const QPointF delta = event->localPos() - m_pressPos;
    item->centre = m_startCentre - QPointF(delta.x() / photo.width(), delta.y() / photo.height());
    item->centre = item->crop().center(); // where the crop can reach
    update();
    Q_EMIT cropChanged(item->id, false);
}

void PaneroPrintCropView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_dragging)
        return;
    m_dragging = false;
    setCursor(Qt::OpenHandCursor);
    if (PaneroPrintItem *item = current()) {
        trace("crop moved");
        Q_EMIT cropChanged(item->id, true);
    }
}

void PaneroPrintCropView::mouseDoubleClickEvent(QMouseEvent *)
{
    PaneroPrintItem *item = current();
    if (!item || item->fit)
        return;
    item->zoom = 1;
    item->centre = QPointF(0.5, 0.5);
    m_dragging = false;
    update();
    trace("crop reset");
    Q_EMIT cropChanged(item->id, true);
}

void PaneroPrintCropView::wheelEvent(QWheelEvent *event)
{
    PaneroPrintItem *item = current();
    if (!item || item->fit) {
        event->ignore();
        return;
    }
    const double steps = event->angleDelta().y() / 120.0;
    zoomAt(item->zoom * std::pow(1.15, steps), event->position());
    trace("crop zoomed");
    Q_EMIT cropChanged(item->id, true);
}

void PaneroPrintCropView::setZoom(double zoom)
{
    if (current())
        zoomAt(zoom, frameRect().center());
}

void PaneroPrintCropView::zoomAt(double zoom, const QPointF &at)
{
    PaneroPrintItem *item = current();
    if (!item)
        return;
    zoom = std::min(maximumZoom, std::max(1.0, zoom));
    // The point of the photo under the pointer stays there.
    const QRectF frame = frameRect();
    const QRectF before = photoRect();
    const QPointF unit((at.x() - before.left()) / before.width(), (at.y() - before.top()) / before.height());
    item->zoom = zoom;
    const QRectF c = item->crop(); // the new crop size
    const double w = frame.width() / c.width();
    const double h = frame.height() / c.height();
    const QPointF left(unit.x() - (at.x() - frame.left()) / w, unit.y() - (at.y() - frame.top()) / h);
    item->centre = QPointF(left.x() + c.width() / 2, left.y() + c.height() / 2);
    item->centre = item->crop().center();
    update();
}

void PaneroPrintCropView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    placeButton();
}

void PaneroPrintCropView::placeButton()
{
    const QRectF frame = frameRect();
    m_add->adjustSize();
    const QSize size = m_add->sizeHint() + QSize(24, 8);
    m_add->resize(size);
    m_add->move(int(frame.center().x() - size.width() / 2.0), int(frame.center().y()));
}

void PaneroPrintCropView::trace(const char *what) const
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        return;
    const PaneroPrintItem *item = current();
    if (!item)
        return;
    const QRectF c = item->crop();
    const auto n = [](double v) { return QString::number(v, 'f', 3); }; // C locale, for the tests
    fprintf(stderr, "ui: print %s item=%d zoom=%s crop=%s,%s,%sx%s\n", what, item->id, qPrintable(n(item->zoom)), qPrintable(n(c.x())),
            qPrintable(n(c.y())), qPrintable(n(c.width())), qPrintable(n(c.height())));
}

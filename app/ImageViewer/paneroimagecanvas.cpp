/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagecanvas.h"

#include <QBuffer>
#include <QKeyEvent>
#include <QMovie>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QTouchEvent>
#include <QWheelEvent>

PaneroImageCanvas::PaneroImageCanvas(QWidget *parent, WheelMode wheelMode)
    : QAbstractScrollArea(parent)
    , m_wheelMode(wheelMode)
{
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setBackgroundRole(QPalette::Base);
    viewport()->setAttribute(Qt::WA_AcceptTouchEvents, wheelMode == WheelMode::Browse);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
}

PaneroImageCanvas::~PaneroImageCanvas()
{
    stopMovie();
}

void PaneroImageCanvas::stopMovie()
{
    if (m_movie) {
        m_movie->stop();
        delete m_movie;
        m_movie = nullptr;
    }
    delete m_buffer;
    m_buffer = nullptr;
}

void PaneroImageCanvas::clear()
{
    stopMovie();
    m_image = QImage();
    m_originalSize = QSize();
    updateScrollBars();
    viewport()->update();
}

void PaneroImageCanvas::setImage(const QImage &image, const QSize &originalSize)
{
    stopMovie();
    m_image = image;
    m_originalSize = originalSize.isValid() ? originalSize : image.size();
    m_fit = true;
    m_zoom = 1.0;
    updateScrollBars();
    viewport()->update();
    emit zoomChanged();
}

void PaneroImageCanvas::replaceFrame(const QImage &image)
{
    m_image = image;
    updateScrollBars();
    viewport()->update();
    Q_EMIT zoomChanged();
}

void PaneroImageCanvas::setAnimation(const QByteArray &data, const QByteArray &format, const QImage &firstFrame)
{
    setImage(firstFrame, firstFrame.size());
    m_buffer = new QBuffer;
    m_buffer->setData(data);
    m_buffer->open(QIODevice::ReadOnly);
    m_movie = new QMovie(m_buffer, format);
    m_movie->setCacheMode(QMovie::CacheNone);
    connect(m_movie, &QMovie::frameChanged, this, [this]() {
        m_image = m_movie->currentImage();
        viewport()->update();
    });
    m_movie->start();
}

double PaneroImageCanvas::displayScale() const
{
    if (m_image.isNull())
        return 1.0;
    // the loaded frame may be smaller than the original (big photos are scaled down)
    const double frameToOriginal = m_originalSize.width() > 0 ? double(m_originalSize.width()) / m_image.width() : 1.0;
    if (m_fit) {
        // Fit never enlarges beyond 100% (one photo pixel per device pixel).
        const QSize area = viewport()->size();
        const double fit = qMin(double(area.width()) / m_originalSize.width(), double(area.height()) / m_originalSize.height());
        return qMin(1.0 / devicePixelRatioF(), fit) * frameToOriginal;
    }
    return m_zoom * frameToOriginal;
}

double PaneroImageCanvas::effectiveZoom() const
{
    if (m_image.isNull() || m_originalSize.width() <= 0)
        return 1.0;
    return displayScale() * m_image.width() / m_originalSize.width();
}

int PaneroImageCanvas::zoomPercent() const
{
    return qRound(effectiveZoom() * devicePixelRatioF() * 100);
}

bool PaneroImageCanvas::fitsAtActualSize() const
{
    if (!m_originalSize.isValid())
        return true;
    const QSizeF device = QSizeF(viewport()->size()) * devicePixelRatioF();
    return m_originalSize.width() <= device.width() && m_originalSize.height() <= device.height();
}

void PaneroImageCanvas::zoomBy(double factor)
{
    if (m_image.isNull())
        return;
    const double current = effectiveZoom();
    m_fit = false;
    m_zoom = qBound(0.02, current * factor, 32.0);
    updateScrollBars();
    viewport()->update();
    emit zoomChanged();
}

void PaneroImageCanvas::setFit()
{
    m_fit = true;
    updateScrollBars();
    viewport()->update();
    emit zoomChanged();
}

void PaneroImageCanvas::setZoomPercent(int percent)
{
    if (m_image.isNull() || percent <= 0)
        return;
    m_fit = false;
    m_zoom = percent / 100.0 / devicePixelRatioF();
    updateScrollBars();
    viewport()->update();
    emit zoomChanged();
}

void PaneroImageCanvas::setActualSize()
{
    m_fit = false;
    m_zoom = 1.0 / devicePixelRatioF();
    updateScrollBars();
    viewport()->update();
    emit zoomChanged();
}

void PaneroImageCanvas::updateScrollBars()
{
    const double s = displayScale();
    const QSize shown(qRound(m_image.width() * s), qRound(m_image.height() * s));
    const QSize area = viewport()->size();
    // A fitted photo never scrolls; rounding could otherwise add a one-pixel range and a scroll bar.
    horizontalScrollBar()->setRange(0, m_fit ? 0 : qMax(0, shown.width() - area.width()));
    verticalScrollBar()->setRange(0, m_fit ? 0 : qMax(0, shown.height() - area.height()));
    horizontalScrollBar()->setPageStep(area.width());
    verticalScrollBar()->setPageStep(area.height());
    horizontalScrollBar()->setSingleStep(24);
    verticalScrollBar()->setSingleStep(24);
}

QRectF PaneroImageCanvas::imageRect() const
{
    const double scale = displayScale();
    const QSizeF shown(m_image.width() * scale, m_image.height() * scale);
    const QSize area = viewport()->size();
    const double x = shown.width() < area.width() ? (area.width() - shown.width()) / 2 : -horizontalScrollBar()->value();
    const double y = shown.height() < area.height() ? (area.height() - shown.height()) / 2 : -verticalScrollBar()->value();
    return QRectF(x, y, shown.width(), shown.height());
}

void PaneroImageCanvas::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    if (m_image.isNull())
        return;
    const QRectF target = imageRect();
    if (m_image.hasAlphaChannel()) {
        // checkerboard behind transparent images
        const int cell = 8;
        const QColor a = palette().color(QPalette::Base);
        const QColor b = a.lightness() < 128 ? a.lighter(130) : a.darker(108);
        p.save();
        p.setClipRect(target);
        const QRectF visible = target.intersected(viewport()->rect());
        for (int cy = int(visible.top()) / cell * cell; cy < visible.bottom(); cy += cell)
            for (int cx = int(visible.left()) / cell * cell; cx < visible.right(); cx += cell)
                p.fillRect(cx, cy, cell, cell, ((cx / cell + cy / cell) & 1) ? a : b);
        p.restore();
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform, displayScale() < 2.0);
    p.drawImage(target, m_image);
    if (m_crop.isEmpty())
        return;
    const QRectF box(target.x() + m_crop.x() * target.width(), target.y() + m_crop.y() * target.height(),
                     m_crop.width() * target.width(), m_crop.height() * target.height());
    QPainterPath shaded;
    shaded.addRect(target);
    shaded.addRect(box);
    p.fillPath(shaded, QColor(0, 0, 0, 140));
    p.setPen(QPen(Qt::white, 1));
    p.drawRect(box);
    if (m_cropGrid) {
        for (int third = 1; third <= 2; ++third) {
            const double x = box.left() + box.width() * third / 3;
            const double y = box.top() + box.height() * third / 3;
            p.drawLine(QPointF(x, box.top()), QPointF(x, box.bottom()));
            p.drawLine(QPointF(box.left(), y), QPointF(box.right(), y));
        }
    }
    for (const QPointF &corner : {box.topLeft(), box.topRight(), box.bottomLeft(), box.bottomRight()}) {
        p.fillRect(QRectF(corner - QPointF(4, 4), QSizeF(8, 8)), Qt::white);
    }
}

void PaneroImageCanvas::setCrop(const QRectF &rect, bool grid, double ratio)
{
    m_crop = rect;
    m_cropGrid = grid;
    m_cropRatio = ratio;
    if (rect.isEmpty())
        m_cropDrag = false;
    viewport()->update();
}

void PaneroImageCanvas::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateScrollBars();
    if (m_fit)
        emit zoomChanged();
}

void PaneroImageCanvas::zoomAt(double factor, const QPointF &position)
{
    if (m_image.isNull())
        return;
    const QPointF point = (position - imageRect().topLeft()) / displayScale();
    zoomBy(factor);
    const QPointF offset = point * displayScale() - position;
    horizontalScrollBar()->setValue(qRound(offset.x()));
    verticalScrollBar()->setValue(qRound(offset.y()));
}

void PaneroImageCanvas::wheelEvent(QWheelEvent *event)
{
    const int delta = event->angleDelta().y();
    if (event->modifiers() & Qt::ControlModifier) {
        if (delta != 0) {
            const double factor = delta > 0 ? 1.25 : 0.8;
            if (m_wheelMode == WheelMode::Browse)
                zoomAt(factor, event->position());
            else
                zoomBy(factor);
        }
        event->accept();
        return;
    }
    if (m_wheelMode == WheelMode::Browse) {
        int browseDelta = delta != 0 ? delta : event->angleDelta().x();
        if (event->phase() != Qt::NoScrollPhase) {
            if (event->phase() == Qt::ScrollBegin || event->phase() == Qt::ScrollEnd) {
                m_scrollGesture = {};
                m_gestureBrowsed = false;
            }
            if (event->phase() == Qt::ScrollMomentum || event->phase() == Qt::ScrollEnd || m_gestureBrowsed) {
                event->accept();
                return;
            }
            m_scrollGesture += event->pixelDelta().isNull() ? event->angleDelta() : event->pixelDelta();
            browseDelta = qAbs(m_scrollGesture.x()) > qAbs(m_scrollGesture.y()) ? m_scrollGesture.x() : m_scrollGesture.y();
            if (qAbs(browseDelta) < 48)
                browseDelta = 0;
            m_gestureBrowsed = browseDelta != 0;
        }
        if (browseDelta != 0)
            Q_EMIT browseRequested(browseDelta > 0 ? -1 : 1);
        event->accept();
        return;
    }
    QAbstractScrollArea::wheelEvent(event);
}

bool PaneroImageCanvas::viewportEvent(QEvent *event)
{
    const auto type = event->type();
    if (m_wheelMode != WheelMode::Browse || m_image.isNull()
        || (type != QEvent::TouchBegin && type != QEvent::TouchUpdate && type != QEvent::TouchEnd))
        return QAbstractScrollArea::viewportEvent(event);

    const auto points = static_cast<QTouchEvent *>(event)->touchPoints();
    if (points.size() != 1)
        return QAbstractScrollArea::viewportEvent(event);
    const QPoint position = points.first().pos().toPoint();
    if (type == QEvent::TouchBegin) {
        m_touchStart = position;
        m_touchScroll = QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
    } else {
        const QPoint offset = position - m_touchStart;
        if (!m_fit) {
            horizontalScrollBar()->setValue(m_touchScroll.x() - offset.x());
            verticalScrollBar()->setValue(m_touchScroll.y() - offset.y());
        } else if (type == QEvent::TouchEnd && qAbs(offset.x()) >= 48 && qAbs(offset.x()) > qAbs(offset.y())) {
            Q_EMIT browseRequested(offset.x() > 0 ? -1 : 1);
        }
    }
    event->accept();
    return true;
}

void PaneroImageCanvas::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        zoomBy(1.25);
        return;
    case Qt::Key_Minus:
        zoomBy(0.8);
        return;
    case Qt::Key_0:
        setFit();
        return;
    case Qt::Key_1:
        setActualSize();
        return;
    default:
        break;
    }
    QAbstractScrollArea::keyPressEvent(event);
}

void PaneroImageCanvas::mousePressEvent(QMouseEvent *event)
{
    setFocus(Qt::MouseFocusReason);
    if (event->button() == Qt::MiddleButton) {
        Q_EMIT fullScreenRequested(true);
        return;
    }
    if (!m_crop.isEmpty() && event->button() == Qt::LeftButton) {
        const QRectF target = imageRect();
        const QPointF cursor = event->localPos() - target.topLeft();
        m_cropOrigin = QPointF(cursor.x() / target.width(), cursor.y() / target.height());
        m_cropStart = m_crop;
        m_cropEdges = {};
        if (qAbs(m_cropOrigin.x() - m_crop.left()) * target.width() < 12)
            m_cropEdges |= Qt::LeftEdge;
        else if (qAbs(m_cropOrigin.x() - m_crop.right()) * target.width() < 12)
            m_cropEdges |= Qt::RightEdge;
        if (qAbs(m_cropOrigin.y() - m_crop.top()) * target.height() < 12)
            m_cropEdges |= Qt::TopEdge;
        else if (qAbs(m_cropOrigin.y() - m_crop.bottom()) * target.height() < 12)
            m_cropEdges |= Qt::BottomEdge;
        m_cropDrag = m_crop.contains(m_cropOrigin) || m_cropEdges != Qt::Edges();
        return;
    }
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragStart = event->pos();
        m_dragScroll = QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
        viewport()->setCursor(Qt::ClosedHandCursor);
    }
}

void PaneroImageCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (m_cropDrag) {
        const auto target = imageRect();
        const auto cursor = event->localPos() - target.topLeft();
        const QPointF delta = QPointF(cursor.x() / target.width(), cursor.y() / target.height()) - m_cropOrigin;
        auto rect = m_cropStart;
        const double minWidth = qMin(0.02, rect.width());
        const double minHeight = qMin(0.02, rect.height());
        if (m_cropEdges == Qt::Edges()) {
            rect.translate(qBound(-rect.left(), delta.x(), 1 - rect.right()), qBound(-rect.top(), delta.y(), 1 - rect.bottom()));
        } else {
            if (m_cropEdges.testFlag(Qt::LeftEdge))
                rect.setLeft(qBound(0.0, rect.left() + delta.x(), rect.right() - minWidth));
            if (m_cropEdges.testFlag(Qt::RightEdge))
                rect.setRight(qBound(rect.left() + minWidth, rect.right() + delta.x(), 1.0));
            if (m_cropEdges.testFlag(Qt::TopEdge))
                rect.setTop(qBound(0.0, rect.top() + delta.y(), rect.bottom() - minHeight));
            if (m_cropEdges.testFlag(Qt::BottomEdge))
                rect.setBottom(qBound(rect.top() + minHeight, rect.bottom() + delta.y(), 1.0));
            if (m_cropRatio > 0) {
                const double width = qMin(rect.width(), rect.height() * m_cropRatio);
                const double height = width / m_cropRatio;
                if (m_cropEdges.testFlag(Qt::LeftEdge))
                    rect.setLeft(rect.right() - width);
                else
                    rect.setWidth(width);
                if (m_cropEdges.testFlag(Qt::TopEdge))
                    rect.setTop(rect.bottom() - height);
                else
                    rect.setHeight(height);
            }
        }
        m_crop = rect;
        viewport()->update();
        Q_EMIT cropMoved(rect, false);
        return;
    }
    if (!m_dragging)
        return;
    const QPoint d = event->pos() - m_dragStart;
    horizontalScrollBar()->setValue(m_dragScroll.x() - d.x());
    verticalScrollBar()->setValue(m_dragScroll.y() - d.y());
    viewport()->update();
}

void PaneroImageCanvas::mouseReleaseEvent(QMouseEvent *)
{
    if (m_cropDrag) {
        m_cropDrag = false;
        Q_EMIT cropMoved(m_crop, true);
    }
    m_dragging = false;
    viewport()->unsetCursor();
}

void PaneroImageCanvas::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (m_wheelMode == WheelMode::Browse) {
        if (event->button() == Qt::LeftButton)
            Q_EMIT fullScreenRequested(false);
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;
    if (m_fit)
        setActualSize();
    else
        setFit();
}

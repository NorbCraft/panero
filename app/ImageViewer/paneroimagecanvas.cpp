/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagecanvas.h"
#include "paneroeditrecipe.h"

#include <QBuffer>
#include <QCursor>
#include <QtMath>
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
        const QSize area = viewport()->size().shrunkBy(QMargins(m_fitMargin, m_fitMargin, m_fitMargin, m_fitMargin)).expandedTo(QSize(1, 1));
        const double fit = qMin(double(area.width()) / m_originalSize.width(), double(area.height()) / m_originalSize.height());
        return qMin(1.0 / devicePixelRatioF(), fit) * frameToOriginal;
    }
    return m_zoom * frameToOriginal;
}

bool PaneroImageCanvas::isFitted() const
{
    return m_frame.isEmpty() ? m_fit : m_cropZoom <= 1.0001;
}

QSizeF PaneroImageCanvas::cropContent() const
{
    return QSizeF(PaneroImageOps::canvasArea(m_frame.oriented, m_frame.straighten).size());
}

double PaneroImageCanvas::cropFitScale() const
{
    const QSizeF content = cropContent();
    const QSizeF area = QSizeF(viewport()->size()) - QSizeF(2 * m_fitMargin, 2 * m_fitMargin);
    if (content.isEmpty())
        return 1.0;
    return qMin(1.0 / devicePixelRatioF(), qMin(qMax(1.0, area.width()) / content.width(), qMax(1.0, area.height()) / content.height()));
}

double PaneroImageCanvas::maximumCropZoom() const
{
    return qMax(1.0, 4.0 / devicePixelRatioF() / qMax(1e-6, cropFitScale()));
}

double PaneroImageCanvas::effectiveZoom() const
{
    if (!m_frame.isEmpty())
        return cropFitScale() * m_cropZoom;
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
    // + and − keep the middle of the view where it is.
    zoomAt(factor, QPointF(viewport()->width() / 2.0, viewport()->height() / 2.0));
}

void PaneroImageCanvas::zoomTo(double factor)
{
    if (m_image.isNull())
        return;
    if (!m_frame.isEmpty()) {
        m_cropZoom = qBound(1.0, m_cropZoom * factor, maximumCropZoom());
        updateScrollBars();
        viewport()->update();
        emit zoomChanged();
        return;
    }
    const double current = effectiveZoom();
    m_fit = false;
    m_zoom = qBound(0.02, current * factor, 32.0);
    updateScrollBars();
    viewport()->update();
    emit zoomChanged();
}

void PaneroImageCanvas::setFit()
{
    if (!m_frame.isEmpty())
        m_cropZoom = 1.0;
    m_fit = true;
    updateScrollBars();
    viewport()->update();
    emit zoomChanged();
}

void PaneroImageCanvas::setZoomPercent(int percent)
{
    if (m_image.isNull() || percent <= 0)
        return;
    if (!m_frame.isEmpty()) {
        m_cropZoom = qBound(1.0, percent / 100.0 / devicePixelRatioF() / qMax(1e-6, cropFitScale()), maximumCropZoom());
        updateScrollBars();
        viewport()->update();
        emit zoomChanged();
        return;
    }
    m_fit = false;
    m_zoom = percent / 100.0 / devicePixelRatioF();
    updateScrollBars();
    viewport()->update();
    emit zoomChanged();
}

void PaneroImageCanvas::setActualSize()
{
    if (!m_frame.isEmpty()) {
        setZoomPercent(100);
        return;
    }
    m_fit = false;
    m_zoom = 1.0 / devicePixelRatioF();
    updateScrollBars();
    viewport()->update();
    emit zoomChanged();
}

void PaneroImageCanvas::updateScrollBars()
{
    if (!m_frame.isEmpty()) {
        // The crop tool scrolls when zoomed in, with room for the handles.
        const QSizeF shown = cropContent() * effectiveZoom();
        const QSize area = viewport()->size();
        horizontalScrollBar()->setRange(0, qMax(0, qCeil(shown.width() + 2 * m_fitMargin - area.width())));
        verticalScrollBar()->setRange(0, qMax(0, qCeil(shown.height() + 2 * m_fitMargin - area.height())));
        horizontalScrollBar()->setPageStep(area.width());
        verticalScrollBar()->setPageStep(area.height());
        horizontalScrollBar()->setSingleStep(24);
        verticalScrollBar()->setSingleStep(24);
        return;
    }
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
    if (!m_frame.isEmpty()) {
        // The crop tool: the area of the turned photo, fitted with its margin
        // and zoomed; centred while it fits, scrolled otherwise.
        const QSizeF shown = cropContent() * effectiveZoom();
        const QSize area = viewport()->size();
        const double x = shown.width() + 2 * m_fitMargin <= area.width() ? (area.width() - shown.width()) / 2
                                                                           : m_fitMargin - horizontalScrollBar()->value();
        const double y = shown.height() + 2 * m_fitMargin <= area.height() ? (area.height() - shown.height()) / 2
                                                                             : m_fitMargin - verticalScrollBar()->value();
        return QRectF(QPointF(x, y), shown);
    }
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
    if (!m_frame.isEmpty()) {
        // The crop tool shows the level photo turned while drawing, so a new
        // angle needs no new rendering (owner, 0.3.0~dev.3: straightening lagged).
        const QRect area = PaneroImageOps::canvasArea(m_frame.oriented, m_frame.straighten);
        const double scale = target.width() / qMax(1, area.width());
        const QSizeF photo(m_frame.oriented.width() * scale, m_frame.oriented.height() * scale);
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.translate(target.center());
        p.rotate(m_frame.straighten / 10.0);
        p.drawImage(QRectF(QPointF(-photo.width() / 2, -photo.height() / 2), photo), m_image);
        p.restore();
        paintCrop(p);
        return;
    }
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
}

void PaneroImageCanvas::paintCrop(QPainter &p)
{
    const QRectF box = cropBox();
    p.setRenderHint(QPainter::Antialiasing);
    // Outside the frame dimmed but visible, also the straightened photo's corners.
    QPainterPath shaded;
    shaded.addRect(QRectF(viewport()->rect()));
    shaded.addRect(box);
    p.fillPath(shaded, QColor(0, 0, 0, 150));
    // Every line is white on a dark edge, so it shows on light and dark photos.
    const QColor shadow(0, 0, 0, 150);
    auto line = [&p, &shadow](const QPointF &from, const QPointF &to, double width, int alpha) {
        p.setPen(QPen(shadow, width + 2, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(from, to);
        QColor white(Qt::white);
        white.setAlpha(alpha);
        p.setPen(QPen(white, width, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(from, to);
    };
    const int lines = m_frame.fineGrid ? 9 : m_frame.grid || m_cropDrag ? 3 : 0;
    for (int i = 1; i < lines; ++i) {
        const double x = box.left() + box.width() * i / lines;
        const double y = box.top() + box.height() * i / lines;
        line(QPointF(x, box.top()), QPointF(x, box.bottom()), 1, m_frame.fineGrid ? 120 : 170);
        line(QPointF(box.left(), y), QPointF(box.right(), y), 1, m_frame.fineGrid ? 120 : 170);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(shadow, 3));
    p.drawRect(box);
    p.setPen(QPen(Qt::white, 1.5));
    p.drawRect(box);
    // Handles: corner brackets and bars in the middle of each side.
    const double arm = qMin(20.0, qMin(box.width(), box.height()) / 3);
    QPainterPath handles;
    const QPointF corners[] = {box.topLeft(), box.topRight(), box.bottomRight(), box.bottomLeft()};
    for (int i = 0; i < 4; ++i) {
        const QPointF c = corners[i];
        const double dx = i == 0 || i == 3 ? arm : -arm;
        const double dy = i < 2 ? arm : -arm;
        handles.moveTo(c + QPointF(dx, 0));
        handles.lineTo(c);
        handles.lineTo(c + QPointF(0, dy));
    }
    if (box.width() > 4 * arm) {
        handles.moveTo(box.center().x() - arm / 2, box.top());
        handles.lineTo(box.center().x() + arm / 2, box.top());
        handles.moveTo(box.center().x() - arm / 2, box.bottom());
        handles.lineTo(box.center().x() + arm / 2, box.bottom());
    }
    if (box.height() > 4 * arm) {
        handles.moveTo(box.left(), box.center().y() - arm / 2);
        handles.lineTo(box.left(), box.center().y() + arm / 2);
        handles.moveTo(box.right(), box.center().y() - arm / 2);
        handles.lineTo(box.right(), box.center().y() + arm / 2);
    }
    p.setPen(QPen(shadow, 6, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    p.drawPath(handles);
    p.setPen(QPen(Qt::white, 4, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    p.drawPath(handles);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        // Window tests find the frame on screen from this line.
        const QRect shown = QRect(viewport()->mapTo(window(), box.topLeft().toPoint()), box.size().toSize());
        if (shown != m_tracedBox) {
            m_tracedBox = shown;
            qInfo("ui: crop frame %d %d %d %d", shown.x(), shown.y(), shown.width(), shown.height());
        }
    }
    if (m_cropDrag) {
        // The size while dragging, in the saved photo's pixels.
        const QRect pixels = PaneroImageOps::cropPixels(m_frame.oriented, m_frame.crop);
        const QString size = QStringLiteral("%1 × %2").arg(pixels.width()).arg(pixels.height());
        QFont font = p.font();
        font.setPointSizeF(font.pointSizeF() * 0.9);
        p.setFont(font);
        const QRectF text = QFontMetricsF(font).boundingRect(size).adjusted(-8, -4, 8, 4);
        QRectF label(box.center() - text.center(), text.size());
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 170));
        p.drawRoundedRect(label, label.height() / 2, label.height() / 2);
        p.setPen(Qt::white);
        p.drawText(label, Qt::AlignCenter, size);
    }
}

QRectF PaneroImageCanvas::cropBox() const
{
    const QRect area = PaneroImageOps::canvasArea(m_frame.oriented, m_frame.straighten);
    const QRectF target = imageRect();
    if (area.isEmpty())
        return {};
    const double scale = target.width() / area.width();
    const QPointF origin = target.topLeft() - QPointF(area.topLeft()) * scale;
    const QSizeF unit(m_frame.oriented.width() * scale, m_frame.oriented.height() * scale);
    return QRectF(origin.x() + m_frame.crop.x() * unit.width(), origin.y() + m_frame.crop.y() * unit.height(),
                  m_frame.crop.width() * unit.width(), m_frame.crop.height() * unit.height());
}

QPointF PaneroImageCanvas::toCrop(const QPointF &position) const
{
    const QRect area = PaneroImageOps::canvasArea(m_frame.oriented, m_frame.straighten);
    const QRectF target = imageRect();
    const double scale = target.width() / qMax(1, area.width());
    const QPointF origin = target.topLeft() - QPointF(area.topLeft()) * scale;
    return QPointF((position.x() - origin.x()) / (m_frame.oriented.width() * scale),
                   (position.y() - origin.y()) / (m_frame.oriented.height() * scale));
}

Qt::Edges PaneroImageCanvas::cropHit(const QPointF &position, bool *inside) const
{
    const QRectF box = cropBox();
    // Generous targets: corners first, then the sides; small frames keep a middle to move.
    const double reach = qMin(14.0, qMin(box.width(), box.height()) / 4 + 4);
    Qt::Edges edges;
    const bool nearX = position.x() > box.left() - reach && position.x() < box.right() + reach;
    const bool nearY = position.y() > box.top() - reach && position.y() < box.bottom() + reach;
    if (nearY && qAbs(position.x() - box.left()) < reach)
        edges |= Qt::LeftEdge;
    else if (nearY && qAbs(position.x() - box.right()) < reach)
        edges |= Qt::RightEdge;
    if (nearX && qAbs(position.y() - box.top()) < reach)
        edges |= Qt::TopEdge;
    else if (nearX && qAbs(position.y() - box.bottom()) < reach)
        edges |= Qt::BottomEdge;
    *inside = edges == Qt::Edges() && box.contains(position);
    return edges;
}

void PaneroImageCanvas::updateCropCursor(const QPointF &position)
{
    bool inside = false;
    const Qt::Edges edges = cropHit(position, &inside);
    Qt::CursorShape shape = Qt::ArrowCursor;
    if (edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge))
        shape = Qt::SizeFDiagCursor;
    else if (edges == (Qt::RightEdge | Qt::TopEdge) || edges == (Qt::LeftEdge | Qt::BottomEdge))
        shape = Qt::SizeBDiagCursor;
    else if (edges & (Qt::LeftEdge | Qt::RightEdge))
        shape = Qt::SizeHorCursor;
    else if (edges & (Qt::TopEdge | Qt::BottomEdge))
        shape = Qt::SizeVerCursor;
    else if (inside)
        shape = Qt::SizeAllCursor;
    else if (!isFitted())
        shape = Qt::OpenHandCursor; // drag to move the zoomed photo
    if (shape == Qt::ArrowCursor)
        viewport()->unsetCursor();
    else
        viewport()->setCursor(shape);
}

QRectF PaneroImageCanvas::dragCrop(const QPointF &position) const
{
    const QSizeF oriented(m_frame.oriented);
    const int angle = m_frame.straighten;
    const QPointF delta = toCrop(position) - m_cropOrigin;
    const QRectF start = m_cropStart;
    if (m_cropEdges == Qt::Edges()) {
        // Moving: each direction on its own, so the frame slides along an edge.
        const QRectF across = PaneroImageOps::limitCrop(oriented, angle, start, start.translated(delta.x(), 0));
        return PaneroImageOps::limitCrop(oriented, angle, across, across.translated(0, delta.y()));
    }
    // At least about 24 pixels on screen.
    const QRectF box = cropBox();
    const double minWidth = qMin(start.width(), 24 * start.width() / qMax(1.0, box.width()));
    const double minHeight = qMin(start.height(), 24 * start.height() / qMax(1.0, box.height()));
    double left = start.left();
    double right = start.right();
    double top = start.top();
    double bottom = start.bottom();
    if (m_cropEdges & Qt::LeftEdge)
        left = qMin(left + delta.x(), right - minWidth);
    if (m_cropEdges & Qt::RightEdge)
        right = qMax(right + delta.x(), left + minWidth);
    if (m_cropEdges & Qt::TopEdge)
        top = qMin(top + delta.y(), bottom - minHeight);
    if (m_cropEdges & Qt::BottomEdge)
        bottom = qMax(bottom + delta.y(), top + minHeight);
    const bool horizontal = m_cropEdges & (Qt::LeftEdge | Qt::RightEdge);
    const bool vertical = m_cropEdges & (Qt::TopEdge | Qt::BottomEdge);
    if (m_frame.ratio <= 0) {
        // Free: one side after the other, so a corner slides along the photo's edge.
        const QRectF across(QPointF(left, start.top()), QPointF(right, start.bottom()));
        const QRectF first = PaneroImageOps::limitCrop(oriented, angle, start, across);
        const QRectF wanted(QPointF(first.left(), top), QPointF(first.right(), bottom));
        return PaneroImageOps::limitCrop(oriented, angle, first, wanted);
    }
    // A fixed ratio, in crop units.
    const double ratio = m_frame.ratio * oriented.height() / oriented.width();
    double width = right - left;
    double height = bottom - top;
    if (horizontal && vertical) {
        // The side that moved more leads.
        if (qAbs(width - start.width()) / start.width() >= qAbs(height - start.height()) / start.height())
            height = width / ratio;
        else
            width = height * ratio;
        if (m_cropEdges & Qt::LeftEdge)
            left = start.right() - width;
        else
            left = start.left();
        if (m_cropEdges & Qt::TopEdge)
            top = start.bottom() - height;
        else
            top = start.top();
    } else if (horizontal) {
        height = width / ratio;
        top = start.center().y() - height / 2;
    } else {
        width = height * ratio;
        left = start.center().x() - width / 2;
    }
    return PaneroImageOps::limitCrop(oriented, angle, start, QRectF(left, top, width, height));
}

void PaneroImageCanvas::setCropFrame(const PaneroCropFrame &frame)
{
    const bool was = !m_frame.isEmpty();
    m_frame = frame;
    if (frame.isEmpty()) {
        m_cropDrag = false;
        if (was) {
            viewport()->setMouseTracking(m_trackingBeforeCrop);
            viewport()->unsetCursor();
        }
    } else if (!was) {
        // Hovering shows which handle the pointer is on; the tool starts fitted.
        m_trackingBeforeCrop = viewport()->hasMouseTracking();
        viewport()->setMouseTracking(true);
        m_cropZoom = 1.0;
    }
    if (!frame.isEmpty())
        m_cropZoom = qBound(1.0, m_cropZoom, maximumCropZoom());
    updateScrollBars();
    viewport()->update();
}

void PaneroImageCanvas::setFitMargin(int margin)
{
    if (m_fitMargin == margin)
        return;
    m_fitMargin = margin;
    updateScrollBars();
    viewport()->update();
    if (m_fit)
        Q_EMIT zoomChanged();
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
    if (!m_frame.isEmpty()) {
        // The point under @p position stays there, as when viewing.
        const QRectF before = imageRect();
        const QPointF unit((position.x() - before.left()) / qMax(1.0, before.width()), (position.y() - before.top()) / qMax(1.0, before.height()));
        zoomTo(factor);
        const QRectF after = imageRect();
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() + qRound(after.left() + unit.x() * after.width() - position.x()));
        verticalScrollBar()->setValue(verticalScrollBar()->value() + qRound(after.top() + unit.y() * after.height() - position.y()));
        viewport()->update();
        return;
    }
    // The photo's point under @p position stays there (owner, 0.3.0~dev.4).
    const QPointF point = (position - imageRect().topLeft()) / displayScale();
    zoomTo(factor);
    const QRectF shown = imageRect();
    const QPointF offset = point * displayScale() - position;
    if (shown.width() > viewport()->width())
        horizontalScrollBar()->setValue(qRound(offset.x()));
    if (shown.height() > viewport()->height())
        verticalScrollBar()->setValue(qRound(offset.y()));
    viewport()->update();
}

void PaneroImageCanvas::wheelEvent(QWheelEvent *event)
{
    const int delta = event->angleDelta().y();
    if (event->modifiers() & Qt::ControlModifier) {
        // Ctrl+wheel zooms at the pointer, in View and in Edit.
        if (delta != 0)
            zoomAt(delta > 0 ? 1.25 : 0.8, event->position());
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
    // 0 and 1 alone; with Ctrl+Alt they rate the photo (PH-7).
    const bool plainDigit = !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    if ((event->key() == Qt::Key_0 || event->key() == Qt::Key_1) && !plainDigit) {
        QAbstractScrollArea::keyPressEvent(event);
        return;
    }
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
        Q_EMIT middleClicked();
        return;
    }
    if (!m_frame.isEmpty() && event->button() == Qt::LeftButton) {
        bool inside = false;
        m_cropEdges = cropHit(event->localPos(), &inside);
        m_cropOrigin = toCrop(event->localPos());
        m_cropStart = m_frame.crop;
        m_cropDrag = inside || m_cropEdges != Qt::Edges();
        if (!m_cropDrag && !isFitted()) {
            // Outside the frame, a zoomed photo is moved by dragging.
            m_dragging = true;
            m_dragStart = event->pos();
            m_dragScroll = QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
            viewport()->setCursor(Qt::ClosedHandCursor);
        }
        viewport()->update();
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
        m_frame.crop = dragCrop(event->localPos());
        viewport()->update();
        Q_EMIT cropMoved(m_frame.crop, false);
        return;
    }
    if (!m_frame.isEmpty() && !m_dragging) {
        updateCropCursor(event->localPos());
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
        viewport()->update();
        if (m_frame.crop != m_cropStart)
            Q_EMIT cropMoved(m_frame.crop, true);
        return;
    }
    m_dragging = false;
    viewport()->unsetCursor();
    if (!m_frame.isEmpty())
        updateCropCursor(viewport()->mapFromGlobal(QCursor::pos()));
}

void PaneroImageCanvas::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (m_wheelMode == WheelMode::Browse) {
        if (event->button() == Qt::LeftButton)
            Q_EMIT photoDoubleClicked();
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;
    if (!m_frame.isEmpty()) {
        // Applies the crop (8.2); outside the frame a double-click does nothing.
        if (cropBox().contains(event->localPos()))
            Q_EMIT cropApplied();
        return;
    }
    if (m_fit)
        setActualSize();
    else
        setFit();
}

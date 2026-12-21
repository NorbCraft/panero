/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGECANVAS_H
#define PANEROIMAGECANVAS_H

#include <QAbstractScrollArea>
#include <QImage>
#include <QPoint>
#include <QRectF>
#include "panerowheelsteps.h"

class QBuffer;
class QPainter;
class QMovie;

/// What the crop tool shows over the photo (dev/REVIEW-2026-12.md 8.2). The
/// canvas's image is then the level turned photo (no straightening), which
/// the canvas turns by @c straighten while drawing; the whole straightened
/// photo fits the view (PaneroImageOps::canvasArea).
struct PaneroCropFrame {
    QRectF crop; ///< in units of the turned photo (PaneroEditRecipe::crop)
    QSize oriented; ///< the turned photo in pixels
    int straighten = 0; ///< tenths of a degree
    double ratio = 0; ///< width/height in pixels; 0: free
    bool grid = true; ///< thirds
    bool fineGrid = false; ///< a fine grid for straightening
    bool isEmpty() const
    {
        return crop.isEmpty() || oriented.isEmpty();
    }
};

/// Shared image canvas: fits big images into the panel, zoom with Ctrl+wheel,
/// + / - / 0 (fit) / 1 (100 %), drag to pan. Animated GIF/WebP play.
class PaneroImageCanvas : public QAbstractScrollArea
{
    Q_OBJECT
public:
    enum class WheelMode { Scroll, Browse };

    explicit PaneroImageCanvas(QWidget *parent = nullptr, WheelMode wheelMode = WheelMode::Scroll);
    ~PaneroImageCanvas() override;
    void setImage(const QImage &image, const QSize &originalSize);
    /// plays @p data with QMovie (from memory: the file is not read again)
    void setAnimation(const QByteArray &data, const QByteArray &format, const QImage &firstFrame);
    void clear();
    /// No photo shown.
    bool isEmpty() const { return m_image.isNull(); }
    void replaceFrame(const QImage &image);
    /// True when the photo (or the crop tool's whole photo) fits the view.
    bool isFitted() const;
    /// on-screen size / original size
    double effectiveZoom() const;
    /// Zoom in percent of device pixels: 100 shows one photo pixel per
    /// screen pixel, also on HiDPI screens.
    int zoomPercent() const;
    /// True when the whole photo already fits at 100%, so Fit and 100% look the same.
    bool fitsAtActualSize() const;
    void zoomBy(double factor);
    void setFit();
    void setActualSize();
    /// Shows the photo at @p percent of its device-pixel size.
    void setZoomPercent(int percent);
    void setWheelMode(WheelMode mode) { m_wheelMode = mode; }
    /// Shows the crop frame; an empty frame ends the crop tool. The crop tool
    /// zooms like the photo (D-053): Fit shows the whole turned photo.
    void setCropFrame(const PaneroCropFrame &frame);
    /// Space kept around a fitted photo (the crop tool's handles).
    void setFitMargin(int margin);
    /// Where the image is on the viewport, the image and the size it stands
    /// for (the markup layer draws over it, PH-5).
    QRectF photoRect() const { return imageRect(); }
    const QImage &image() const { return m_image; }
    QSize logicalSize() const { return m_originalSize; }

signals:
    void zoomChanged();
    void browseRequested(int step);
    /// A left double-click on the photo while browsing (goes back to Panero).
    void photoDoubleClicked();
    /// A middle click (switches full screen unless turned off).
    void middleClicked();
    void cropMoved(const QRectF &rect, bool committed);
    /// A double-click inside the crop frame.
    void cropApplied();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    bool viewportEvent(QEvent *event) override;

private:
    double displayScale() const; ///< frame pixels -> screen pixels
    QRectF imageRect() const;
    void zoomAt(double factor, const QPointF &position);
    void zoomTo(double factor);
    void updateScrollBars();
    void stopMovie();
    void paintCrop(QPainter &p);
    QRectF cropBox() const; ///< the crop frame on screen
    QPointF toCrop(const QPointF &position) const; ///< screen → crop units
    Qt::Edges cropHit(const QPointF &position, bool *inside) const;
    void updateCropCursor(const QPointF &position);
    QRectF dragCrop(const QPointF &position) const;
    /// The crop tool: the whole straightened photo's size in pixels, the
    /// scale that fits it and the largest zoom (400 %).
    QSizeF cropContent() const;
    double cropFitScale() const;
    double maximumCropZoom() const;

    QImage m_image;
    QSize m_originalSize;
    QBuffer *m_buffer = nullptr;
    QMovie *m_movie = nullptr;
    bool m_fit = true;
    double m_zoom = 1.0; ///< relative to the original size, when not fitting
    QPoint m_dragStart;
    QPoint m_dragScroll;
    bool m_dragging = false;
    QPoint m_touchStart;
    QPoint m_touchScroll;
    PaneroWheelSteps m_wheelSteps;
    WheelMode m_wheelMode;
    PaneroCropFrame m_frame;
    QRectF m_cropStart;
    QPointF m_cropOrigin;
    Qt::Edges m_cropEdges;
    bool m_cropDrag = false;
    bool m_trackingBeforeCrop = false;
    int m_fitMargin = 0;
    double m_cropZoom = 1.0; ///< the crop tool's zoom, 1 = fitted
    QRect m_tracedBox;
};

#endif // PANEROIMAGECANVAS_H

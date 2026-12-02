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

class QBuffer;
class QMovie;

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
    void replaceFrame(const QImage &image);
    bool isFitted() const { return m_fit; }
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
    void setCrop(const QRectF &rect, bool grid, double ratio);

signals:
    void zoomChanged();
    void browseRequested(int step);
    /// A left double-click on the photo while browsing (goes back to Panero).
    void photoDoubleClicked();
    /// A middle click (switches full screen unless turned off).
    void middleClicked();
    void cropMoved(const QRectF &rect, bool committed);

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
    void updateScrollBars();
    void stopMovie();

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
    QPoint m_scrollGesture;
    bool m_gestureBrowsed = false;
    WheelMode m_wheelMode;
    QRectF m_crop;
    QRectF m_cropStart;
    QPointF m_cropOrigin;
    Qt::Edges m_cropEdges;
    double m_cropRatio = 0;
    bool m_cropDrag = false;
    bool m_cropGrid = false;
};

#endif // PANEROIMAGECANVAS_H

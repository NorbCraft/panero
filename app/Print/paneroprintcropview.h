/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPRINTCROPVIEW_H
#define PANEROPRINTCROPVIEW_H

#include "paneroprintlayout.h"

#include <QImage>
#include <QWidget>

class QPushButton;

/// The Crop tab of Print mode (D-052): one photo large behind a fixed frame
/// of its print size, the rest of the photo dimmed around it. Dragging moves
/// the photo in the frame, the wheel zooms at the pointer, a double-click
/// resets. With "Whole photo" the frame shows the whole photo on white.
/// A photo that is not in the print is shown with an Add button.
class PaneroPrintCropView : public QWidget
{
    Q_OBJECT

public:
    static constexpr double maximumZoom = 8;

    explicit PaneroPrintCropView(PaneroPrintLayout *layout, QWidget *parent = nullptr);

    /// Shows @p item (0: a photo that is not in the print) with @p image, the
    /// photo as it prints (turned and edited) at any size.
    void setPhoto(int item, const QImage &image);
    int item() const
    {
        return m_item;
    }
    /// The line under the frame: the size and the sharpness.
    void setCaption(const QString &caption);
    /// Zooms around the frame's centre (the panel's slider).
    void setZoom(double zoom);
    /// The frame in widget coordinates.
    QRectF frameRect() const;

Q_SIGNALS:
    /// The crop of the shown item changed; @p committed after a drag ends.
    void cropChanged(int item, bool committed);
    void addRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    PaneroPrintItem *current() const;
    /// Where the whole photo lies, in widget coordinates.
    QRectF photoRect() const;
    void zoomAt(double zoom, const QPointF &at);
    void placeButton();
    void trace(const char *what) const;

    PaneroPrintLayout *m_layout;
    int m_item = 0;
    QImage m_image;
    QString m_caption;
    QPushButton *m_add;
    bool m_dragging = false;
    QPointF m_pressPos;
    QPointF m_startCentre;
};

#endif

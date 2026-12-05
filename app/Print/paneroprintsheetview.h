/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPRINTSHEETVIEW_H
#define PANEROPRINTSHEETVIEW_H

#include "paneroprintrender.h"

#include <QWidget>

/// The sheet preview of Print Photos: the paper to scale with the area the
/// printer cannot reach shaded, the photos, and their problems. Click
/// selects, dragging moves a photo, double-click adjusts its crop (drag
/// moves the photo in its frame, the wheel zooms, Esc or Enter ends).
class PaneroPrintSheetView : public QWidget
{
    Q_OBJECT

public:
    explicit PaneroPrintSheetView(PaneroPrintLayout *layout, QWidget *parent = nullptr);

    void setImages(const PaneroPrintRender::Images &images);
    void setPreviewImage(int item, const QImage &image);
    int sheet() const
    {
        return m_sheet;
    }
    void setSheet(int sheet);
    /// The selected placement (index into the layout's placements), or -1.
    int selected() const
    {
        return m_selected;
    }
    int selectedItem() const;
    /// Selects the first copy of @p item, showing its sheet.
    void selectItem(int item);
    bool cropping() const
    {
        return m_cropping;
    }
    void setCropping(bool on);
    /// Where placement @p index is drawn, in widget coordinates.
    QRectF widgetRect(int index) const;

Q_SIGNALS:
    void selectionChanged(int item);
    /// A photo was moved (the layout is manual now).
    void moved();
    /// The crop of @p item changed.
    void cropChanged(int item);
    void croppingChanged(bool on);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    /// Paper to widget: scale (pixels per mm) and the paper's top-left.
    double scale() const;
    QPointF origin() const;
    QPointF toMm(const QPointF &widget) const;
    int placementAt(const QPointF &widget) const;
    void trace(const char *what) const;

    PaneroPrintLayout *m_layout;
    PaneroPrintRender::Images m_images;
    int m_sheet = 0;
    int m_selected = -1;
    bool m_cropping = false;
    bool m_dragging = false;
    QPointF m_pressMm;
    QPointF m_startTopLeft;
    QPointF m_startCentre;
};

#endif

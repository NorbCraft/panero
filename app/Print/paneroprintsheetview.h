/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPRINTSHEETVIEW_H
#define PANEROPRINTSHEETVIEW_H

#include "paneroprintrender.h"

#include <QAbstractScrollArea>

class QLabel;
class QToolButton;

/// The sheets of Print and Photo Sheet (D-053): the papers to scale, one
/// under the other, with the area the printer cannot reach shaded and the
/// photos on them. The wheel scrolls through the sheets, Ctrl+wheel zooms
/// at the pointer; a bar at the bottom says which sheet is shown and moves
/// to the others. Click selects (a frame only), dragging moves a photo on
/// its sheet, double-click asks for its crop.
class PaneroPrintSheetView : public QAbstractScrollArea
{
    Q_OBJECT

public:
    explicit PaneroPrintSheetView(PaneroPrintLayout *layout, QWidget *parent = nullptr);

    void setImages(const PaneroPrintRender::Images &images);
    void setPreviewImage(int item, const QImage &image);
    /// The layout changed (sheets, sizes, paper): new scroll range.
    void layoutChanged();
    /// The sheet in the middle of the view.
    int sheet() const;
    /// Scrolls so @p sheet is shown.
    void showSheet(int sheet);
    /// The selected placement (index into the layout's placements), or -1.
    int selected() const
    {
        return m_selected;
    }
    int selectedItem() const;
    /// Selects the first copy of @p item (0: none) and shows its sheet.
    void selectItem(int item);
    /// Where placement @p index is drawn, in viewport coordinates.
    QRectF widgetRect(int index) const;
    /// The text on an empty sheet.
    void setEmptyText(const QString &text);
    /// The sheet bar's buttons, for the window tests.
    QToolButton *previousButton() const
    {
        return m_previous;
    }
    QToolButton *nextButton() const
    {
        return m_next;
    }

Q_SIGNALS:
    void selectionChanged(int item);
    /// A photo was moved (the layout is manual now).
    void moved();
    /// Double-click: the user wants to crop @p item.
    void cropRequested(int item);
    /// The sheet in the middle of the view changed.
    void sheetChanged(int sheet);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    /// Pixels per mm: one sheet fits the view at zoom 1.
    double scale() const;
    QSizeF contentSize() const;
    /// The top-left corner of @p sheet in viewport coordinates.
    QPointF sheetOrigin(int sheet) const;
    int sheetAt(const QPointF &position) const;
    int placementAt(const QPointF &position) const;
    void zoomAt(double factor, const QPointF &position);
    void updateScrollRange();
    void updateBar();
    void trace(const char *what) const;

    PaneroPrintLayout *m_layout;
    PaneroPrintRender::Images m_images;
    QString m_emptyText;
    double m_zoom = 1.0;
    int m_selected = -1;
    int m_shownSheet = -1;
    bool m_dragging = false;
    QPointF m_pressMm;
    QPointF m_startTopLeft;
    QWidget *m_bar;
    QToolButton *m_previous;
    QToolButton *m_next;
    QLabel *m_barLabel;
};

#endif

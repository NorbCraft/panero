/*
    SPDX-FileCopyrightText: 2002 Shie Erlich <erlich@users.sourceforge.net>
    SPDX-FileCopyrightText: 2002 Rafi Yanai <yanai@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef KRINTERDETAILEDVIEW_H
#define KRINTERDETAILEDVIEW_H

// QtCore
#include <QVector>
// QtGui
#include <QFont>
// QtWidgets
#include <QTreeView>
#include <QTimer>

#include "krinterview.h"

class QMouseEvent;
class QKeyEvent;
class QDragEnterEvent;

class KrInterDetailedView : public QTreeView, public KrInterView
{
    Q_OBJECT

public:
    KrInterDetailedView(QWidget *parent, KrViewInstance &instance, KConfig *cfg);
    ~KrInterDetailedView() override;

    void updateView() override;

    bool ensureVisibilityAfterSelect() override {
        return false;
    }
    int  itemsPerPage() override;
    void setSortMode(KrViewProperties::ColumnType sortColumn, bool descending) override;
    void setFileIconSize(int size) override;
    void doRestoreSettings(KConfigGroup grp) override;

protected slots:
    void renameCurrentItem() override;
    void sectionResized(int, int, int);
    void sectionMoved(int, int, int);
    void currentChanged(const QModelIndex & current, const QModelIndex & previous) override;

protected:
    void setup() override;
    void copySettingsFrom(KrView *other) override;
    void saveSettings(KConfigGroup grp, KrViewProperties::PropertyType properties) override;

    // Don't do anything, selections are handled by the mouse handler
    void setSelection(const QRect &, QItemSelectionModel::SelectionFlags) override {}
    void selectAll() override {}

    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *ev) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    bool event(QEvent * e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dragLeaveEvent(QDragLeaveEvent *e) override;
    void dropEvent(QDropEvent *) override;
    bool eventFilter(QObject *object, QEvent *event) override;
    bool viewportEvent(QEvent * event) override;
    void drawRow(QPainter *painter, const QStyleOptionViewItem &options,
                 const QModelIndex &index) const override;

    QRect itemRect(const FileItem *fileitem) override;

    void showContextMenu(const QPoint & p) override;
    void recalculateColumnSizes();

private:
    /// A column edge the user drags: the width moves between this column and the next
    /// visible one, so the panel stays filled (Panero, dev.5 owner note).
    void tradeWithNeighbour(int column, int delta);
    int textWidth(int column) const; ///< what the column's longest text and its title need
    /// A Name column wider than the panel, in a folder with shorter names.
    void shrinkToNames();
    void traceColumns() const; ///< PANERO_UI_TRACE: "ui: columns x=… y=… name=… sum=… width=…"
    /// The model learns that an optional column (Date Taken, Rating, the metadata
    /// columns of FM-5) is shown or hidden: it reads their values only then.
    void tellModelColumn(int column);
    /// Panero (FM-5): the rows on screen go to the model, which reads their metadata.
    void reportVisibleRows();
    /// Panero (FM-2): the Folder column shows while the rows are search results.
    void updatePlacesColumn();

    QFont _viewFont;
    bool _autoResizeColumns;
    bool _adjusting = false; ///< Panero: a resize made by this view, not by the user
    /// Panero: the panel's width when the user dragged a column wider than the panel
    /// (the list scrolls sideways until the panel's width changes); 0 otherwise
    int _overflowWidth = 0;
    mutable QHash<int, int> _textWidths; ///< textWidth(), for one drag or listing
    bool _headerPressed = false; ///< Panero: a mouse button went down on the header (a column drag)
    QTimer *_visibleRowsTimer = nullptr;
    mutable QString _tracedPlaces; ///< the last "ui: column places" line (traced when it changes)
};
#endif // __krinterview__

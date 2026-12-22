/*
    SPDX-FileCopyrightText: 2002 Shie Erlich <erlich@users.sourceforge.net>
    SPDX-FileCopyrightText: 2002 Rafi Yanai <yanai@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "krinterdetailedview.h"
#include "../panerotheme.h"

// QtCore
#include <QDir>
#include <QHashIterator>
#include <QDebug>
// QtWidgets
#include <QApplication>
#include <QDirModel>
#include <QHeaderView>
#include <QMenu>
#include <QToolTip>

#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>
#include <KIOWidgets/KDirLister>

#include "krviewfactory.h"
#include "krviewitemdelegate.h"
#include "krviewitem.h"
#include "listmodel.h"
#include "../FileSystem/krpermhandler.h"
#include "../defaults.h"
#include "../krglobal.h"
#include "krmousehandler.h"
#include "../krcolorcache.h"
#include "../GUI/krstyleproxy.h"
#include "../compat.h"
#include "../../FileSystem/panerofilefacts.h"

#include <QScrollBar>

#include <cstdio>

namespace
{
/// The columns hidden unless the user shows them, and the key that remembers it.
struct OptionalColumn {
    int column;
    const char *key;
};
const OptionalColumn s_optionalColumns[] = {
    {KrViewProperties::DateTaken, "Show Date Taken"},
    {KrViewProperties::Rating, "Show Rating"},
    {KrViewProperties::Dimensions, "Show Dimensions"},
    {KrViewProperties::Duration, "Show Duration"},
    {KrViewProperties::Pages, "Show Pages"},
    {KrViewProperties::Artist, "Show Artist"},
    {KrViewProperties::Album, "Show Album"},
    {KrViewProperties::Camera, "Show Camera"},
};

/// The metadata columns need KFileMetaData; without it they are not offered.
bool offered(int column)
{
    if (column == KrViewProperties::Folder)
        return false; // shown by itself in search results (FM-2)
    return !ListModel::isFactColumn(column) || PaneroFileFacts::available();
}

/// A width that fits the column's usual values and its title with the sort arrow (FM-5),
/// instead of Qt's default.
int fittingWidth(int column, const QFontMetrics &metrics, const QHeaderView *header, const QString &title)
{
    QString sample;
    switch (column) {
    case KrViewProperties::Dimensions:
        sample = QStringLiteral("8888 × 8888");
        break;
    case KrViewProperties::Duration:
        sample = QStringLiteral("8:88:88");
        break;
    case KrViewProperties::Pages:
        sample = QStringLiteral("8888");
        break;
    case KrViewProperties::Camera:
        sample = QStringLiteral("Canon EOS R6 II");
        break;
    case KrViewProperties::Folder:
        sample = QStringLiteral("~/Documents/Projects");
        break;
    default:
        sample = QStringLiteral("Sample Artist");
        break;
    }
    return qMax(metrics.horizontalAdvance(sample + QStringLiteral("    ")), header->fontMetrics().horizontalAdvance(title) + 32);
}
}

KrInterDetailedView::KrInterDetailedView(QWidget *parent, KrViewInstance &instance, KConfig *cfg):
        QTreeView(parent),
        KrInterView(instance, cfg, this),
        _autoResizeColumns(true)
{
    connect(_mouseHandler, &KrMouseHandler::renameCurrentItem, this, &KrInterDetailedView::renameCurrentItem);
    setWidget(this);

    KConfigGroup grpSvr(_config, "Look&Feel");
    _viewFont = grpSvr.readEntry("Filelist Font", _FilelistFont);

    setModel(_model);
    setRootIsDecorated(false);
    setItemsExpandable(false);
    setAllColumnsShowFocus(true);
    setUniformRowHeights(true);

    setMouseTracking(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);

    setSelectionMode(QAbstractItemView::NoSelection);
    setSelectionModel(new DummySelectionModel(_model, this));

    header()->installEventFilter(this);
    header()->viewport()->installEventFilter(this);
    header()->setSectionResizeMode(QHeaderView::Interactive);
    header()->setStretchLastSection(false);

    auto *style = new KrStyleProxy();
    style->setParent(this);
    setStyle(style);
    viewport()->setStyle(style); // for custom tooltip delay
    header()->setStyle(style);   // Panero: same sort arrow on every platform

    setItemDelegate(new KrViewItemDelegate(this));

    connect(header(), &QHeaderView::sectionResized, this, &KrInterDetailedView::sectionResized);
    connect(header(), &QHeaderView::sectionMoved, this, &KrInterDetailedView::sectionMoved);

    // Panero (FM-5): the rows on screen, after scrolling, resizing or sorting settles
    _visibleRowsTimer = new QTimer(this);
    _visibleRowsTimer->setSingleShot(true);
    _visibleRowsTimer->setInterval(60);
    connect(_visibleRowsTimer, &QTimer::timeout, this, &KrInterDetailedView::reportVisibleRows);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, _visibleRowsTimer, QOverload<>::of(&QTimer::start));
    connect(verticalScrollBar(), &QScrollBar::rangeChanged, _visibleRowsTimer, QOverload<>::of(&QTimer::start));
    connect(_model, &QAbstractItemModel::layoutChanged, _visibleRowsTimer, QOverload<>::of(&QTimer::start));
    connect(_model, &QAbstractItemModel::layoutChanged, this, &KrInterDetailedView::updatePlacesColumn);
    connect(_model, &QAbstractItemModel::layoutChanged, this, &KrInterDetailedView::shrinkToNames);
}

void KrInterDetailedView::updatePlacesColumn()
{
    // Panero (FM-2): search results show the Folder column, right after the name
    const bool show = _model->hasPlaces();
    if (show == !header()->isSectionHidden(KrViewProperties::Folder))
        return;
    if (show) {
        header()->showSection(KrViewProperties::Folder);
        const int after = header()->visualIndex(KrViewProperties::Name) + 1;
        if (header()->visualIndex(KrViewProperties::Folder) != after)
            header()->moveSection(header()->visualIndex(KrViewProperties::Folder), after);
        // its width: what is left beside the other columns, the Name column keeping the larger part
        const QFontMetrics metrics(_viewFont);
        const int fitting = fittingWidth(KrViewProperties::Folder, metrics, header(),
                                         _model->headerData(KrViewProperties::Folder, Qt::Horizontal).toString());
        int others = 0;
        for (int i = 0; i != _model->columnCount(); i++) {
            if (i != KrViewProperties::Name && i != KrViewProperties::Folder && !isColumnHidden(i))
                others += header()->sectionSize(i);
        }
        const int room = header()->width() - others;
        const int least = metrics.horizontalAdvance(QLatin1Char('x')) * 8;
        header()->resizeSection(KrViewProperties::Folder, qBound(least, room * 2 / 5, qMax(least, fitting)));
    } else {
        header()->hideSection(KrViewProperties::Folder);
    }
    if (_autoResizeColumns)
        recalculateColumnSizes();
}

void KrInterDetailedView::reportVisibleRows()
{
    if (!_model->ready() || _model->rowCount() == 0)
        return;
    const QModelIndex top = indexAt(QPoint(0, 0));
    const QModelIndex bottom = indexAt(QPoint(0, viewport()->height() - 1));
    _model->setVisibleRows(top.isValid() ? top.row() : 0, bottom.isValid() ? bottom.row() : _model->rowCount() - 1);
    traceColumns(); // once laid out (the header may not have been visible at its first size)
}

void KrInterDetailedView::tellModelColumn(int column)
{
    const bool visible = !header()->isSectionHidden(column);
    if (column == KrViewProperties::DateTaken)
        _model->setDateTakenVisible(visible);
    else if (column == KrViewProperties::Rating)
        _model->setRatingVisible(visible);
    else
        _model->setFactColumnVisible(column, visible);
}

KrInterDetailedView::~KrInterDetailedView()
{
    delete _properties;
    _properties = nullptr;
    delete _operator;
    _operator = nullptr;
}

void KrInterDetailedView::currentChanged(const QModelIndex & current, const QModelIndex & previous)
{
    if (_model->ready()) {
        KrViewItem * item = getKrViewItem(currentIndex());
        op()->emitCurrentChanged(item);
    }
    QTreeView::currentChanged(current, previous);
}

void KrInterDetailedView::doRestoreSettings(KConfigGroup grp)
{
    auto headerView = header();

    // Panero: a new key. Krusader turned "AutoResizeColumns" off for a tab as soon as a
    // column was dragged, after which its columns no longer followed the window (dev.5
    // owner note: the left panel stayed fixed); such tabs start filled again.
    _autoResizeColumns = grp.readEntry("Fit Columns", true);

    QByteArray savedState = grp.readEntry("Saved State", QByteArray());
    if (savedState.isEmpty()) {
        hideColumn(KrViewProperties::Type);
        hideColumn(KrViewProperties::Permissions);
        hideColumn(KrViewProperties::Owner);
        hideColumn(KrViewProperties::Group);
        hideColumn(KrViewProperties::Changed);
        hideColumn(KrViewProperties::Accessed);
        // Panero: no rwx column for new profiles (Windows: the bits mean nothing there; Linux,
        // D-045 B21: it takes the room the names need); the header's menu shows it again
        hideColumn(KrViewProperties::KrPermissions);
        headerView->resizeSection(KrViewProperties::Ext, QFontMetrics(_viewFont).horizontalAdvance("tar.bz2  "));
        headerView->resizeSection(KrViewProperties::KrPermissions, QFontMetrics(_viewFont).horizontalAdvance("rwx  "));
        headerView->resizeSection(KrViewProperties::Size, QFontMetrics(_viewFont).horizontalAdvance("9") * 10);

        QDateTime tmp(QDate(2099, 12, 29), QTime(23, 59));
        QString desc = QLocale().toString(tmp, QLocale::ShortFormat) + "  ";

        headerView->resizeSection(KrViewProperties::Modified, QFontMetrics(_viewFont).horizontalAdvance(desc));
    } else {
        headerView->restoreState(savedState);

        // do not show new columns by default; restoreState() shows columns not saved
        if (KrGlobal::sCurrentConfigVersion < KrGlobal::sConfigVersion) {
            hideColumn(KrViewProperties::Changed);
            hideColumn(KrViewProperties::Accessed);
        }

        _model->setExtensionEnabled(!isColumnHidden(KrViewProperties::Ext));
    }

    // hidden unless shown by the user (a saved state from before a column existed shows it)
    for (const OptionalColumn &optional : s_optionalColumns) {
        setColumnHidden(optional.column, !(offered(optional.column) && grp.readEntry(optional.key, false)));
        tellModelColumn(optional.column);
        // a metadata column never sized by the user (new, or from a state saved before it existed)
        if (ListModel::isFactColumn(optional.column) && headerView->sectionSize(optional.column) == headerView->defaultSectionSize())
            headerView->resizeSection(optional.column, fittingWidth(optional.column, QFontMetrics(_viewFont), headerView,
                                                                    _model->headerData(optional.column, Qt::Horizontal).toString()));
    }

    // the Folder column only in search results (a state saved while they were shown has it)
    setColumnHidden(KrViewProperties::Folder, !_model->hasPlaces());

    // In case a column is assigned zero size for some reason, it's impossible to fix this from interface.
    // We correct this problem by enforcing the minimum width of the column.
    auto minSize = headerView->minimumSectionSize();
    for (int i = KrViewProperties::Ext; i < KrViewProperties::MAX_COLUMNS; i++) {
        if (!headerView->isSectionHidden(i) && headerView->sectionSize(i) < minSize) {
            headerView->resizeSection(i, minSize);
        }
    }

    KrInterView::doRestoreSettings(grp);
}

void KrInterDetailedView::saveSettings(KConfigGroup grp, KrViewProperties::PropertyType properties)
{
    KrInterView::saveSettings(grp, properties);

    grp.writeEntry("Fit Columns", _autoResizeColumns);

    if(properties & KrViewProperties::PropColumns) {
        QByteArray state = header()->saveState();
        grp.writeEntry("Saved State", state);
        for (const OptionalColumn &optional : s_optionalColumns)
            grp.writeEntry(optional.key, !isColumnHidden(optional.column));
    }
}

int KrInterDetailedView::itemsPerPage()
{
    QRect rect = visualRect(currentIndex());
    if (!rect.isValid()) {
        for (int i = 0; i != _model->rowCount(); i++) {
            rect = visualRect(_model->index(i, 0));
            if (rect.isValid())
                break;
        }
    }
    if (!rect.isValid())
        return 0;
    int size = (height() - header()->height()) / rect.height();
    if (size < 0)
        size = 0;
    return size;
}

void KrInterDetailedView::updateView()
{
}

void KrInterDetailedView::setup()
{
    setSortMode(_properties->sortColumn, (_properties->sortOptions & KrViewProperties::Descending));
    setSortingEnabled(true);
}

void KrInterDetailedView::keyPressEvent(QKeyEvent *e)
{
    if (!e || !_model->ready())
        return ; // subclass bug
    if (handleKeyEvent(e))    // did the view class handled the event?
        return;
    QTreeView::keyPressEvent(e);
}

void KrInterDetailedView::mousePressEvent(QMouseEvent * ev)
{
    if (!_mouseHandler->mousePressEvent(ev))
        QTreeView::mousePressEvent(ev);
}

void KrInterDetailedView::mouseReleaseEvent(QMouseEvent * ev)
{
    if (!_mouseHandler->mouseReleaseEvent(ev))
        QTreeView::mouseReleaseEvent(ev);
}

void KrInterDetailedView::mouseDoubleClickEvent(QMouseEvent *ev)
{
    if (!_mouseHandler->mouseDoubleClickEvent(ev))
        QTreeView::mouseDoubleClickEvent(ev);
}

void KrInterDetailedView::mouseMoveEvent(QMouseEvent * ev)
{
    if (!_mouseHandler->mouseMoveEvent(ev))
        QTreeView::mouseMoveEvent(ev);
}

void KrInterDetailedView::wheelEvent(QWheelEvent *ev)
{
    if (!_mouseHandler->wheelEvent(ev))
        QTreeView::wheelEvent(ev);
}

void KrInterDetailedView::dragEnterEvent(QDragEnterEvent *ev)
{
    if (!_mouseHandler->dragEnterEvent(ev))
        QTreeView::dragEnterEvent(ev);
}

void KrInterDetailedView::dragMoveEvent(QDragMoveEvent *ev)
{
    QTreeView::dragMoveEvent(ev);
    _mouseHandler->dragMoveEvent(ev);
}

void KrInterDetailedView::dragLeaveEvent(QDragLeaveEvent *ev)
{
    if (!_mouseHandler->dragLeaveEvent(ev))
        QTreeView::dragLeaveEvent(ev);
}

void KrInterDetailedView::dropEvent(QDropEvent *ev)
{
    if (!_mouseHandler->dropEvent(ev))
        QTreeView::dropEvent(ev);
}

bool KrInterDetailedView::event(QEvent * e)
{
    _mouseHandler->otherEvent(e);
    return QTreeView::event(e);
}

void KrInterDetailedView::renameCurrentItem()
{
    QModelIndex nameIndex = _model->index(currentIndex().row(), KrViewProperties::Name);

    // cycle through various text selections if we are in the editing mode already
    if (state() == QAbstractItemView::EditingState) {
        auto delegate = dynamic_cast<KrViewItemDelegate *>(itemDelegate(nameIndex));
        if (!delegate) {
            qWarning() << "KrInterView item delegate is not KrViewItemDelegate, selection is not updated";
            return;
        }

        delegate->cycleEditorSelection();
        return;
    }

    // create and show file name editor
    edit(nameIndex);
    updateEditorData();
    update(nameIndex);
}

bool KrInterDetailedView::eventFilter(QObject *object, QEvent *event)
{
    if (object == header()) {
        if (event->type() == QEvent::ContextMenu) {
            auto *me = dynamic_cast<QContextMenuEvent *>(event);
            showContextMenu(me->globalPos());
            return true;
        } else if (event->type() == QEvent::Resize) {
            recalculateColumnSizes();
            traceColumns();
            return false;
        }
    } else if (object == header()->viewport()) {
        // the header's mouse events arrive at its viewport
        if (event->type() == QEvent::MouseButtonPress) {
            _headerPressed = true;
            _textWidths.clear();
        } else if (event->type() == QEvent::MouseButtonRelease)
            _headerPressed = false;
    }
    return false;
}

void KrInterDetailedView::showContextMenu(const QPoint & p)
{
    QMenu popup(this);
    popup.setTitle(i18n("Columns"));

    QVector<QAction*> actions;

    for(int i = KrViewProperties::Ext; i < KrViewProperties::MAX_COLUMNS; i++) {
        if (!offered(i))
            continue;
        // Panero: the photo and media details after the file's own columns (FM-5)
        if (i == KrViewProperties::DateTaken)
            popup.addSection(i18n("Details"));
        QString text = (_model->headerData(i, Qt::Horizontal)).toString();
        QAction *act = popup.addAction(text);
        act->setCheckable(true);
        act->setChecked(!header()->isSectionHidden(i));
        act->setData(i);
        actions.append(act);
    }

    popup.addSeparator();
    QAction *actAutoResize = popup.addAction(i18n("Automatically Resize Columns"));
    actAutoResize->setCheckable(true);
    actAutoResize->setChecked(_autoResizeColumns);

    QAction *res = popup.exec(p);
    if (res == nullptr)
        return;

    if(res == actAutoResize) {
        _autoResizeColumns = actAutoResize->isChecked();
        recalculateColumnSizes();
    } else {
        int column = res->data().toInt();

        if(header()->isSectionHidden(column)) {
            header()->showSection(column);
            if (ListModel::isFactColumn(column))
                header()->resizeSection(column, fittingWidth(column, QFontMetrics(_viewFont), header(),
                                                             _model->headerData(column, Qt::Horizontal).toString()));
        } else {
            header()->hideSection(column);
        }

        if(KrViewProperties::Ext == column)
            _model->setExtensionEnabled(!header()->isSectionHidden(KrViewProperties::Ext));
        if (column >= KrViewProperties::DateTaken && column <= KrViewProperties::Camera) {
            tellModelColumn(column);
            reportVisibleRows();
        }
    }
    op()->settingsChanged(KrViewProperties::PropColumns);
}

void KrInterDetailedView::sectionResized(int column, int oldSize, int newSize)
{
    if (_adjusting)
        return;
    // Panero: Krusader (from Dolphin) turned the automatic widths off when the user dragged
    // a column edge, so the columns no longer followed the window. Now the dragged edge
    // moves the width between the two columns beside it, and the Name column keeps filling
    // the panel when the window or the splitter changes.
    // (pressed on the header rather than under the mouse: a drag may go past the panel's edge)
    const bool userDrag = (QApplication::mouseButtons() & Qt::LeftButton) && _headerPressed;
    if (userDrag && _autoResizeColumns && oldSize != newSize)
        tradeWithNeighbour(column, newSize - oldSize);
    if (userDrag)
        op()->settingsChanged(KrViewProperties::PropColumns);

    if (oldSize == newSize || !_model->ready())
        return;

    recalculateColumnSizes();
    if (userDrag)
        traceColumns();
}

void KrInterDetailedView::traceColumns() const
{
    // window tests: where the header is, the Name column and whether the columns fill it
    static const bool trace = qEnvironmentVariableIsSet("PANERO_UI_TRACE");
    if (!trace || !header()->isVisible())
        return;
    int sum = 0;
    for (int i = 0; i != _model->columnCount(); i++) {
        if (!isColumnHidden(i))
            sum += header()->sectionSize(i);
    }
    const QPoint at = header()->mapToGlobal(QPoint());
    fprintf(stderr, "ui: columns view=%llx x=%d y=%d name=%d ext=%d sum=%d width=%d\n", (unsigned long long)quintptr(this), at.x(), at.y(),
            header()->sectionSize(KrViewProperties::Name), header()->sectionSize(KrViewProperties::Ext), sum, header()->width());
    // where each shown column's title is (screen coordinates), to click it
    QStringList places;
    for (int i = 0; i != _model->columnCount(); i++) {
        const int middle = header()->sectionViewportPosition(i) + header()->sectionSize(i) / 2;
        if (isColumnHidden(i) || middle < 0 || middle >= header()->width())
            continue; // only the titles on screen
        const QPoint centre = header()->mapToGlobal(QPoint(middle, header()->height() / 2));
        places << QStringLiteral("%1=%2,%3").arg(_model->headerData(i, Qt::Horizontal).toString().remove(QLatin1Char(' '))).arg(centre.x()).arg(centre.y());
    }
    const QString line = places.join(QLatin1Char(' '));
    if (line != _tracedPlaces) {
        _tracedPlaces = line;
        fprintf(stderr, "ui: column places view=%llx %s\n", (unsigned long long)quintptr(this), qPrintable(line));
    }
}

void KrInterDetailedView::tradeWithNeighbour(int column, int delta)
{
    // the columns right of the dragged edge, in the order shown
    QHeaderView *h = header();
    QList<int> right;
    for (int visual = h->visualIndex(column) + 1; visual < h->count(); ++visual) {
        const int logical = h->logicalIndex(visual);
        if (!h->isSectionHidden(logical))
            right << logical;
    }
    if (right.isEmpty())
        return; // the last column: the Name column takes the difference (recalculateColumnSizes)
    _adjusting = true;
    // wider: the next column gives the room its texts do not need, then the one after it;
    // narrower: the next column takes all of it
    int remaining = delta;
    for (int logical : qAsConst(right)) {
        const int size = h->sectionSize(logical);
        const int least = qMin(size, qMax(h->minimumSectionSize(), textWidth(logical)));
        const int wanted = qMax(least, size - remaining);
        h->resizeSection(logical, wanted);
        remaining -= size - wanted;
        if (remaining <= 0)
            break;
    }
    // the columns on the right have nothing left to give: the dragged column grows past the
    // panel's edge and the list scrolls sideways, but only as far as its longest text needs
    // (owner: 0.11.0~dev.1 "not possible to increase", 0.12.0~dev.1 "should not be overly
    // dimensioned"); it is back in the panel when the panel changes its width
    if (remaining > 0) {
        const int size = h->sectionSize(column);
        const int allowed = qMax(size - remaining, qMin(size, textWidth(column)));
        if (allowed != size)
            h->resizeSection(column, allowed);
        if (allowed > size - remaining)
            _overflowWidth = h->width();
    }
    _adjusting = false;
}

int KrInterDetailedView::textWidth(int column) const
{
    // measured once per drag or listing: it goes through the rows
    const auto known = _textWidths.constFind(column);
    if (known != _textWidths.constEnd())
        return *known;
    const int title = header()->fontMetrics().horizontalAdvance(_model->headerData(column, Qt::Horizontal).toString()) + 16;
    return *_textWidths.insert(column, qMax(title, sizeHintForColumn(column) + 4));
}

void KrInterDetailedView::shrinkToNames()
{
    // another folder with shorter names: the Name column is not kept wider than they need
    _textWidths.clear();
    if (_overflowWidth <= 0 || _headerPressed || !_model->ready() || _model->rowCount() == 0)
        return;
    const int size = header()->sectionSize(KrViewProperties::Name);
    const int needed = textWidth(KrViewProperties::Name);
    if (needed < size) {
        _adjusting = true;
        header()->resizeSection(KrViewProperties::Name, needed);
        _adjusting = false;
        recalculateColumnSizes(); // the panel's width again when that is all it takes
        traceColumns();
    }
}

void KrInterDetailedView::sectionMoved(int /*logicalIndex*/, int /*oldVisualIndex*/, int /*newVisualIndex*/)
{
    op()->settingsChanged(KrViewProperties::PropColumns);
}

void KrInterDetailedView::recalculateColumnSizes()
{
    if(!_autoResizeColumns)
        return;
    int sum = 0;
    for (int i = 0; i != _model->columnCount(); i++) {
        if (!isColumnHidden(i))
            sum += header()->sectionSize(i);
    }

    if (_overflowWidth > 0) {
        if (_overflowWidth == header()->width() && sum > header()->width())
            return; // a column the user made wider than the panel
        _overflowWidth = 0;
    }
    if (sum != header()->width()) {
        int delta = sum - header()->width();
        int nameSize = header()->sectionSize(KrViewProperties::Name);
        // Panero: the Name column keeps room for about 14 characters; in a narrower panel the
        // list scrolls sideways instead (upstream left Name at ~20 px, so no name was visible
        // in a small first window; UX-1, D-045)
        const int minName = qMax(header()->minimumSectionSize(), QFontMetrics(_viewFont).horizontalAdvance(QLatin1Char('x')) * 14);
        // (Panero, dev.5: when Name could not give all of it, nothing changed at all, so
        // a narrower panel kept its old widths; now Name goes down to its minimum)
        const int target = qMax(minName, nameSize - delta);
        if (target != nameSize)
            header()->resizeSection(KrViewProperties::Name, target);
    }
}

bool KrInterDetailedView::viewportEvent(QEvent * event)
{
    if (event->type() == QEvent::ToolTip) {
        // only show tooltip if column is not wide enough to show all text. In this case the column
        // data text is abbreviated and the full text is shown as tooltip, see ListModel::data().

        auto *he = dynamic_cast<QHelpEvent*>(event);
        const QModelIndex index = indexAt(he->pos());
        // name column has a detailed tooltip
        if (index.isValid() && index.column() != KrViewProperties::Name) {
            int width = header()->sectionSize(index.column());
            QString text = index.data(Qt::DisplayRole).toString();

            int textWidth = QFontMetrics(_viewFont).horizontalAdvance(text);

            const int textMargin = QApplication::style()->pixelMetric(QStyle::PM_FocusFrameHMargin) + 1;
            textWidth += 2 * textMargin;

            QVariant decor = index.data(Qt::DecorationRole);
            if (decor.isValid() && decor.type() == QVariant::Pixmap) {
                QPixmap p = decor.value<QPixmap>();
                textWidth += p.width() + 2 * textMargin;
            }

            if (textWidth <= width) {
                QToolTip::hideText();
                event->accept();
                return true;
            }
        }
    }
    return QTreeView::viewportEvent(event);
}

void KrInterDetailedView::drawRow(QPainter *painter, const QStyleOptionViewItem &options,
                                  const QModelIndex &index) const
{
    QTreeView::drawRow(painter, options, index);
    if (PaneroTheme::usePaneroColors()) {
        // Panero: solid frame + accent bar across the whole cursor row (grey when the
        // panel is inactive), replacing the dotted focus rectangle
        const QModelIndex current = currentIndex();
        if (current.isValid() && current.row() == index.row()) {
            const int left = -header()->offset();
            const QRect r(qMax(options.rect.left(), left), options.rect.y(),
                          qMin(header()->length(), viewport()->width() - qMax(options.rect.left(), left)),
                          options.rect.height());
            PaneroTheme::paintCurrentFrame(painter, r, _focused);
        }
        return;
    }
    // (may) draw dashed line border around current item row. This is done internally in
    // QTreeView::drawRow() only when panel is focused, we have to repeat it here.
    if (index == currentIndex() && drawCurrent()) {
        QStyleOptionFocusRect o;
        o.backgroundColor = options.palette.color(QPalette::Normal, QPalette::Background);

        const QRect focusRect(0, options.rect.y(), header()->length(), options.rect.height());
        o.rect = style()->visualRect(layoutDirection(), viewport()->rect(), focusRect);

        style()->drawPrimitive(QStyle::PE_FrameFocusRect, &o, painter);
    }
}

void KrInterDetailedView::setSortMode(KrViewProperties::ColumnType sortColumn, bool descending)
{
    Qt::SortOrder sortDir = descending ? Qt::DescendingOrder : Qt::AscendingOrder;
    sortByColumn(sortColumn, sortDir);
}

void KrInterDetailedView::setFileIconSize(int size)
{
    KrView::setFileIconSize(size);
    setIconSize(QSize(fileIconSize(), fileIconSize()));
}

QRect KrInterDetailedView::itemRect(const FileItem *item)
{
    QRect r = visualRect(_model->fileItemIndex(item));
    r.setLeft(0);
    r.setWidth(header()->length());
    return r;
}

void KrInterDetailedView::copySettingsFrom(KrView *other)
{
    if(other->instance() == instance()) { // the other view is of the same type
        auto *v = dynamic_cast<KrInterDetailedView*>(other);
        _autoResizeColumns = v->_autoResizeColumns;
        header()->restoreState(v->header()->saveState());
        _model->setExtensionEnabled(!isColumnHidden(KrViewProperties::Ext));
        for (const OptionalColumn &optional : s_optionalColumns)
            tellModelColumn(optional.column);
        recalculateColumnSizes();
        setFileIconSize(v->fileIconSize());
    }
}

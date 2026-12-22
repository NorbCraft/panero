/*
    SPDX-FileCopyrightText: 2010 Jan Lepper <dehtris@yahoo.de>
    SPDX-FileCopyrightText: 2010-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "krfiletreeview.h"
#include "../panerowording.h"
#include "paneropaths.h"
#include "paneroportaldrag.h"

#include "panelfunc.h"

#include "../defaults.h"
#include "../kractions.h"
#include "../krglobal.h"
#include "../icon.h"
#include "../FileSystem/filesystemprovider.h"
#include "../FileSystem/paneroslowpaths.h"
#include "../compat.h"

#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QDropEvent>
#include <QHeaderView>
#include <QMenu>
#include <QMimeData>
#include <QProxyStyle>
#include "../FileSystem/panerospecialfolders.h"
#include "../icon.h"

#include <KFileItemListProperties>
#include <KJobWidgets>
#include <KToggleAction>
#include <KUrlMimeData>

#include <KI18n/KLocalizedString>
#include <KIO/DropJob>
#include <KIO/Paste>
#include <KIO/PasteJob>
#include <KIOCore/KFileItem>
#include <KIOWidgets/KDirLister>
#include <KIOWidgets/KFileItemDelegate>
#include <KIOWidgets/KPropertiesDialog>
#ifdef Q_OS_WIN
#include "panerowinshell.h"
#include "../FileSystem/panerocloudfiles.h"
#endif


class KrDirModel : public KDirModel
{
public:
    KrDirModel(QWidget *parent) : KDirModel(parent) {}

    /// Panero: dragged folders reach sandboxed apps too (the document portal, D-048)
    QMimeData *mimeData(const QModelIndexList &indexes) const override
    {
        QMimeData *data = KDirModel::mimeData(indexes);
        return data ? PaneroPortalDrag::wrap(data) : nullptr;
    }

    /// Panero: KDirModel answers some questions by reading the disk in the GUI
    /// thread (KFileItem::iconName() stats the folder and looks for .directory,
    /// hasChildren() lists unopened folders, the type column sniffs the mime
    /// type). On a cloud/network mount each of them waits for the drive and
    /// freezes the window while rclone is busy; answer from memory there.
    bool hasChildren(const QModelIndex &parent = QModelIndex()) const override
    {
        if (parent.isValid() && isSlow(parent))
            return rowCount(parent) > 0 || canFetchMore(parent);
        return KDirModel::hasChildren(parent);
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
#ifndef Q_OS_WIN
        if (role == Qt::DecorationRole && index.isValid() && index.column() == Name) {
            const KFileItem item = itemForIndex(index);
            if (item.isDir()) {
                const QString special = PaneroSpecialFolders::iconName(item.localPath());
                return QVariant::fromValue(QIcon(Icon(special.isEmpty() ? QStringLiteral("inode-directory") : special)));
            }
        }
#endif
        if (index.isValid() && (role == Qt::DecorationRole || role == Qt::ToolTipRole || role == ChildCountRole
                                || (role == Qt::DisplayRole && index.column() == Type))
            && isSlow(index)) {
            switch (role) {
            case Qt::DecorationRole:
                return index.column() == Name ? QVariant(QIcon::fromTheme(QStringLiteral("folder"))) : QVariant();
            case Qt::ToolTipRole:
                return itemForIndex(index).text();
            case ChildCountRole:
                return int(ChildCountUnknown);
            default:
                return i18n("Folder"); // the tree lists folders only
            }
        }
#ifdef Q_OS_WIN
        // Windows: the folder icons Explorer shows, as in the file list
        if (role == Qt::DecorationRole && index.column() == KDirModel::Name) {
            const KFileItem item = itemForIndex(index);
            if (!item.isNull() && item.isLocalFile() && PaneroWinShell::useShellIcons(item.isDir())) {
                QPixmap pm = PaneroWinShell::fileIcon(item.localPath(), item.isDir())
                                 .pixmap(KrFileTreeView::IconSize); // shell icons come in 16/32/48 px
                if (pm.isNull()) // every folder has an icon (D-020)
                    pm = QIcon::fromTheme(QStringLiteral("folder")).pixmap(KrFileTreeView::IconSize);
                return QIcon(pm);
            }
        }
        // a cloud sync folder (OneDrive, ...) is a normal folder, as in Explorer:
        // the delegate draws "hidden" items faded
        if (role == KDirModel::FileItemRole && index.column() == KDirModel::Name) {
            const KFileItem item = itemForIndex(index);
            if (!item.isNull() && item.isHidden() && item.isLocalFile() && PaneroCloudFiles::isSyncRoot(item.localPath())) {
                KIO::UDSEntry entry = item.entry();
                entry.replace(KIO::UDSEntry::UDS_HIDDEN, 0);
                return QVariant::fromValue(KFileItem(entry, item.url()));
            }
        }
#endif
        return KDirModel::data(index, role);
    }

protected:
    Qt::ItemFlags flags(const QModelIndex &index) const override
    {
        Qt::ItemFlags itflags = KDirModel::flags(index);
        if (index.column() != KDirModel::Name)
            itflags &= ~Qt::ItemIsDropEnabled;
        return itflags;
    }

private:
    bool isSlow(const QModelIndex &index) const
    {
        const KFileItem item = itemForIndex(index);
        return !item.isNull() && item.isLocalFile() && PaneroSlowPaths::isSlowPath(item.localPath());
    }
};

class TreeStyle : public QProxyStyle
{
public:
    explicit TreeStyle(QStyle *style) : QProxyStyle(style) {}

    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                  QStyleHintReturn *returnData) const override
    {
        if (hint == QStyle::SH_ItemView_ActivateItemOnSingleClick) {
            return true;
        }

        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }
};

/// Panero: fixed comfortable rows (24 px) for the 22 px folder icons
class TreeItemDelegate : public KFileItemDelegate
{
public:
    using KFileItemDelegate::KFileItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize size = KFileItemDelegate::sizeHint(option, index);
        size.setHeight(qMax(int(KrFileTreeView::RowHeight), option.fontMetrics.height() + 4));
        return size;
    }
};

KrFileTreeView::KrFileTreeView(QWidget *parent)
    : QTreeView(parent), mStartTreeFromCurrent(false), mStartTreeFromPlace(true)
{
    mSourceModel = new KrDirModel(this);
    mSourceModel->dirLister()->setDirOnlyMode(true);
    // Panero: no error pop-ups from the tree (the panel reports its own errors;
    // the tree only follows it, e.g. "krarc:/ does not exist" inside an archive)
    static_cast<KCoreDirLister *>(mSourceModel->dirLister())->setAutoErrorHandlingEnabled(false);

    mProxyModel = new KDirSortFilterProxyModel(this);
    mProxyModel->setSourceModel(mSourceModel);
    setModel(mProxyModel);

    KDirLister *dirLister = mSourceModel->dirLister();
    dirLister->setShowingDotFiles(KConfigGroup(krConfig, "Look&Feel").readEntry("Show Hidden", _ShowHidden));
    if (KrActions::actToggleHidden) {
        connect(KrActions::actToggleHidden, &QAction::toggled, this, [dirLister](bool show) {
            dirLister->setShowingDotFiles(show);
            dirLister->emitChanges();
        });
    }

    mFilePlacesModel = new KFilePlacesModel(this);

    setItemDelegate(new TreeItemDelegate(this));
    setIconSize(QSize(IconSize, IconSize));
    setUniformRowHeights(true);

    // drag&drop
    setAcceptDrops(true);
    setDragEnabled(true);
    setDropIndicatorShown(true);
    mSourceModel->setDropsAllowed(KDirModel::DropOnDirectory);

    setStyle(new TreeStyle(style()));
    connect(this, &KrFileTreeView::activated, this, &KrFileTreeView::slotActivated);

    connect(mSourceModel, &KDirModel::expand, this, &KrFileTreeView::slotExpanded);

    QFontMetrics fontMetrics(viewport()->font());
    header()->resizeSection(KDirModel::Name, fontMetrics.horizontalAdvance("WWWWWWWWWWWWWWW"));

    header()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(header(), &QHeaderView::customContextMenuRequested, this,
            &KrFileTreeView::showHeaderContextMenu);

    setBriefMode(true);

    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &KrFileTreeView::customContextMenuRequested, this,
            &KrFileTreeView::slotCustomContextMenuRequested);

    setTree(mStartTreeFromCurrent, mStartTreeFromPlace);
}

void KrFileTreeView::setCurrentUrl(const QUrl &url)
{
    if (!url.isValid() || url.isEmpty()) // Panero: a new tab without a folder yet
        return;
    // Panero: Krusader's virtual folders (search results, virt:/) are no KIO folders; KIO
    // was asked for them ("unknown protocol virt"). Inside an archive (krarc:/) the tree,
    // a tree of file:/ folders, had a root of another protocol ("protocol mismatch").
    // The tree stays where it was.
    if (url.scheme() == QLatin1String("virt") || url.scheme() == QLatin1String("krarc"))
        return;
    mCurrentUrl = url;
    if (url.isLocalFile()) {
        if (mPendingMountUrl == url)
            return;
        mPendingMountUrl = url;
        // The panel can announce a restored URL before the cloud drive is
        // connected. Listing it then can cache an empty root with no watcher
        // to update it. Follow the latest location once the mount is ready.
        if (PaneroSlowPaths::ensureMounted(url.toLocalFile(), this, [this, url](bool ok) {
                if (mPendingMountUrl != url)
                    return;
                mPendingMountUrl.clear();
                if (ok && mCurrentUrl == url) {
                    if (mCurrentTreeBase.isLocalFile()
                        && PaneroSlowPaths::isCloudRoot(mCurrentTreeBase.toLocalFile()))
                        mCurrentTreeBase.clear();
                    setCurrentUrl(url);
                }
            })) {
            return;
        }
    }
    mPendingMountUrl.clear();
    // Panero (2026-12-22, the phone freeze): KIO lists a phone's folder (gvfs) through
    // the gvfs folder, every file a request of its own to the phone; following the
    // panel into the phone's Camera folder kept the phone busy for minutes. The tree
    // shows the phone's top folder; a folder below opens there only when the user
    // opens it in the tree.
    if (url.isLocalFile() && PaneroSlowPaths::isGvfsPath(url.toLocalFile())) {
        setTreeRoot(QUrl::fromLocalFile(PaneroSlowPaths::mountRoot(url.toLocalFile())));
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: tree stays at %s (gvfs)", qPrintable(PaneroSlowPaths::mountRoot(url.toLocalFile())));
        if (isVisible(url)) {
            setCurrentIndex(mProxyModel->mapFromSource(mSourceModel->indexForUrl(url)));
        } else {
            selectionModel()->clearSelection();
            setCurrentIndex(QModelIndex());
        }
        return;
    }
    if (mStartTreeFromCurrent) {
        setTreeRoot(url);
    } else {
        if (mStartTreeFromPlace) {
            // Panero "Start at Home": Home while inside Home, otherwise the drive the
            // folder is on (its mount point) or "/". Upstream used the closest entry of
            // the places list, which jumped to Documents, Downloads, Pictures, ...
            setTreeRoot(PaneroPaths::homeOrDriveRoot(url));
        }
        if (url.adjusted(QUrl::StripTrailingSlash) == mCurrentTreeBase.adjusted(QUrl::StripTrailingSlash)) {
            // Panero: the tree's root itself is not a row - nothing to highlight
            selectionModel()->clearSelection();
            setCurrentIndex(QModelIndex());
        } else if (isVisible(url)) {
            // avoid unwanted scrolling by KDirModel::expandToUrl()
            setCurrentIndex(mProxyModel->mapFromSource(mSourceModel->indexForUrl(url)));
        } else {
            mSourceModel->expandToUrl(url);
        }
    }
}

QUrl KrFileTreeView::urlForProxyIndex(const QModelIndex &index) const
{
    const KFileItem item = mSourceModel->itemForIndex(mProxyModel->mapToSource(index));

    return !item.isNull() ? item.url() : QUrl();
}

void KrFileTreeView::slotActivated(const QModelIndex &index)
{
    const QUrl url = urlForProxyIndex(index);
    if (!url.isValid())
        return;
    // Panero: a click opens the folder and unfolds it; a click on the open, unfolded
    // folder folds it again
    if (isExpanded(index) && url.adjusted(QUrl::StripTrailingSlash) == mCurrentUrl.adjusted(QUrl::StripTrailingSlash)) {
        collapse(index);
        return;
    }
    emit urlActivated(url);
    expand(index);
}

void KrFileTreeView::dropEvent(QDropEvent *event)
{
    QUrl destination = urlForProxyIndex(indexAt(event->pos()));
    if (destination.isEmpty()) {
        return;
    }

    FileSystemProvider::instance().startDropFiles(event, destination, this);
}

void KrFileTreeView::slotExpanded(const QModelIndex &baseIndex)
{
    const QModelIndex index = mProxyModel->mapFromSource(baseIndex);

    expand(index); // expand view now after model was expanded
    selectionModel()->clearSelection();
    selectionModel()->setCurrentIndex(index, QItemSelectionModel::SelectCurrent);

    scrollTo(index);
}

void KrFileTreeView::showHeaderContextMenu()
{
    QMenu popup(this);
    popup.setToolTipsVisible(true);

    QAction *detailAction = popup.addAction(i18n("Show Details"));
    detailAction->setCheckable(true);
    detailAction->setChecked(!briefMode());
    detailAction->setToolTip(i18n("Show columns with details"));

    popup.addSeparator();
    auto *rootActionGroup = new QActionGroup(this);

    QAction *startFromRootAction = popup.addAction(i18n("Start From Root"));
    startFromRootAction->setCheckable(true);
    startFromRootAction->setChecked(!mStartTreeFromCurrent && !mStartTreeFromPlace);
    startFromRootAction->setToolTip(i18n("Set root of the tree to root of filesystem"));
    startFromRootAction->setActionGroup(rootActionGroup);

    QAction *startFromCurrentAction = popup.addAction(i18n("Start From Current"));
    startFromCurrentAction->setCheckable(true);
    startFromCurrentAction->setChecked(mStartTreeFromCurrent);
    startFromCurrentAction->setToolTip(i18n("Set root of the tree to the current folder"));
    startFromCurrentAction->setActionGroup(rootActionGroup);

    QAction *startFromPlaceAction = popup.addAction(i18n("Start From Place"));
    startFromPlaceAction->setCheckable(true);
    startFromPlaceAction->setChecked(mStartTreeFromPlace);
    startFromPlaceAction->setToolTip(
        i18n("Set root of the tree to closest folder listed in 'Places'"));
    startFromPlaceAction->setActionGroup(rootActionGroup);

    QAction *triggeredAction = popup.exec(QCursor::pos());
    if (triggeredAction == detailAction) {
        setBriefMode(!detailAction->isChecked());
    } else if (triggeredAction && triggeredAction->actionGroup() == rootActionGroup) {
        setTree(startFromCurrentAction->isChecked(), startFromPlaceAction->isChecked());
    }
}

void KrFileTreeView::slotCustomContextMenuRequested(const QPoint &point)
{
    const QModelIndex index = indexAt(point);
    if (!index.isValid())
        return;

    const KFileItem fileItem = mSourceModel->itemForIndex(mProxyModel->mapToSource(index));
    const KFileItemListProperties capabilities(KFileItemList() << fileItem);

    auto* popup = new QMenu(this);

    // TODO nice to have: "open with"

    // cut/copy/paste
    QAction* cutAction = new QAction(Icon(QStringLiteral("edit-cut")), i18nc("@action:inmenu", "Cut"), this);
    cutAction->setEnabled(capabilities.supportsMoving());
    connect(cutAction, &QAction::triggered, this, [=]() { copyToClipBoard(fileItem, true); });
    popup->addAction(cutAction);

    QAction* copyAction = new QAction(Icon(QStringLiteral("edit-copy")), i18nc("@action:inmenu", "Copy"), this);
    connect(copyAction, &QAction::triggered, this, [=]() { copyToClipBoard(fileItem, false); });
    popup->addAction(copyAction);

    const QMimeData *mimeData = QApplication::clipboard()->mimeData();
    bool canPaste;
    const QString text = KIO::pasteActionText(mimeData, &canPaste, fileItem);
    QAction* pasteAction = new QAction(Icon(QStringLiteral("edit-paste")), text, this);
    connect(pasteAction, &QAction::triggered, this, [=]() {
        KIO::PasteJob *job = KIO::paste(QApplication::clipboard()->mimeData(), fileItem.url());
        KJobWidgets::setWindow(job, this);
    });
    pasteAction->setEnabled(canPaste);
    popup->addAction(pasteAction);

    popup->addSeparator();

    // TODO nice to have: rename

    // trash
    if (KConfigGroup(krConfig, "General").readEntry("Move To Trash", _MoveToTrash)) {
        QAction* moveToTrashAction = new QAction(Icon(QStringLiteral("user-trash")),
                                                PANERO_TEXT(i18nc("@action:inmenu", "Move to Trash"),
                                                            i18nc("@action:inmenu", "Move to Recycle Bin")), this);
        const bool enableMoveToTrash = capabilities.isLocal() && capabilities.supportsMoving();
        moveToTrashAction->setEnabled(enableMoveToTrash);
        connect(moveToTrashAction, &QAction::triggered, this, [=]() {
            deleteFile(fileItem, true);
        });
        popup->addAction(moveToTrashAction);
    }

    // delete
    QAction *deleteAction = new QAction(Icon(QStringLiteral("edit-delete")),
                                        i18nc("@action:inmenu", "Delete"), this);
    deleteAction->setEnabled(capabilities.supportsDeleting());
    connect(deleteAction, &QAction::triggered, this, [=]() {
        deleteFile(fileItem, false);
    });
    popup->addAction(deleteAction);

    popup->addSeparator();

    // properties
    if (!fileItem.isNull()) {
        QAction* propertiesAction = new QAction(i18nc("@action:inmenu", "Properties"), this);
        propertiesAction->setIcon(Icon(QStringLiteral("document-properties")));
        connect(propertiesAction, &QAction::triggered, this, [=]() {
            KPropertiesDialog* dialog = new KPropertiesDialog(fileItem.url(), this);
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->show();
        });
        popup->addAction(propertiesAction);
    }

    QPointer<QMenu> popupPtr = popup;
    popup->exec(QCursor::pos());
    if (popupPtr.data()) {
        popupPtr.data()->deleteLater();
    }
}

void KrFileTreeView::copyToClipBoard(const KFileItem &fileItem, bool cut) const
{
    auto* mimeData = new QMimeData();

    QList<QUrl> kdeUrls;
    kdeUrls.append(fileItem.url());
    QList<QUrl> mostLocalUrls;
    bool dummy;
    mostLocalUrls.append(fileItem.mostLocalUrl(&dummy));

    KIO::setClipboardDataCut(mimeData, cut);
    KUrlMimeData::setUrls(kdeUrls, mostLocalUrls, mimeData);

    QApplication::clipboard()->setMimeData(PaneroPortalDrag::wrap(mimeData)); // sandboxed apps too (D-048)
}

void KrFileTreeView::deleteFile(const KFileItem &fileItem, bool moveToTrash) const
{
    const QList<QUrl> confirmedFiles =
        ListPanelFunc::confirmDeletion(QList<QUrl>() << fileItem.url(), moveToTrash, false, true);
    if (confirmedFiles.isEmpty())
        return;

    FileSystemProvider::instance().startDeleteFiles(confirmedFiles, moveToTrash);
}

bool KrFileTreeView::briefMode() const
{
    return isColumnHidden(mProxyModel->columnCount() - 1); // find out by last column
}

void KrFileTreeView::setBriefMode(bool brief)
{
    for (int i=1; i < mProxyModel->columnCount(); i++) { // show only first column
        setColumnHidden(i, brief);
    }
}

void KrFileTreeView::setTree(bool startFromCurrent, bool startFromPlace)
{
    mStartTreeFromCurrent = startFromCurrent;
    mStartTreeFromPlace = startFromPlace;

    if (!mStartTreeFromCurrent && !mStartTreeFromPlace) {
        setTreeRoot(QUrl::fromLocalFile(QDir::root().path()));
    }
    setCurrentUrl(mCurrentUrl); // refresh
}

void KrFileTreeView::setTreeRoot(const QUrl &rootBase)
{
    if (rootBase == mCurrentTreeBase) // avoid collapsing the subdirs in tree
        return;

    mCurrentTreeBase = rootBase;
    // Panero: no KDirWatch on a cloud/network mount (it stats, statfs()es and
    // adds inotify watches there in the GUI thread, each waiting for the drive)
    mSourceModel->dirLister()->setAutoUpdate(!(rootBase.isLocalFile() && PaneroSlowPaths::isSlowPath(rootBase.toLocalFile())));
    const bool cloudRoot = rootBase.isLocalFile() && PaneroSlowPaths::isCloudRoot(rootBase.toLocalFile());
    mSourceModel->dirLister()->openUrl(rootBase, cloudRoot ? KCoreDirLister::Reload : KCoreDirLister::NoFlags);
}

void KrFileTreeView::saveSettings(KConfigGroup cfg) const
{
    KConfigGroup group = KConfigGroup(&cfg, "TreeView");
    group.writeEntry("BriefMode", briefMode());
    group.writeEntry("StartFromCurrent", mStartTreeFromCurrent);
    group.writeEntry("StartFromPlace", mStartTreeFromPlace);
}

void KrFileTreeView::restoreSettings(const KConfigGroup &cfg)
{
    const KConfigGroup group = KConfigGroup(&cfg, "TreeView");
    setBriefMode(group.readEntry("BriefMode", true));
    setTree(group.readEntry("StartFromCurrent", false),
                group.readEntry("StartFromPlace", false));
}

bool KrFileTreeView::isVisible(const QUrl &url)
{
    QModelIndex index = indexAt(rect().topLeft());
    while (index.isValid()) {
        if (url == urlForProxyIndex(index)) {
            return true;
        }
        index = indexBelow(index);
    }
    return false;
}

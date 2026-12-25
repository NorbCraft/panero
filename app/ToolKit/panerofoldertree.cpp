/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofoldertree.h"

#include "../FileSystem/paneropaths.h"
#include "../FileSystem/paneroslowpaths.h"
#include "../FileSystem/panerospecialfolders.h"
#include "panerotoolchrome.h"
#include "panerotoolicons.h"

#include <KDirLister>
#include <KDirSortFilterProxyModel>
#include <KFileItem>
#include <KLocalizedString>
#include <kio_version.h>

#include <QFileSystemWatcher>
#include <QHeaderView>
#include <QPainter>
#include <QTimer>
#include <QWindow>

// ================================================================ the model

PaneroFolderModel::PaneroFolderModel(QObject *parent)
    : KDirModel(parent)
{
#ifdef Q_OS_WIN
    // KIO names the top of a drive "C:", and KDE's file watcher finds nothing under that name
    auto *watcher = new QFileSystemWatcher(this);
    auto *look = new QTimer(this);
    look->setSingleShot(true);
    look->setInterval(500);
    connect(static_cast<KCoreDirLister *>(dirLister()), &KCoreDirLister::started, this, [watcher](const QUrl &url) {
        const QString path = PaneroPaths::pathOf(url);
        if (!path.endsWith(QLatin1String(":/")) || watcher->directories().contains(path) || PaneroSlowPaths::mayWait(path))
            return;
        if (!watcher->directories().isEmpty())
            watcher->removePaths(watcher->directories());
        watcher->addPath(path);
    });
    connect(watcher, &QFileSystemWatcher::directoryChanged, look, static_cast<void (QTimer::*)()>(&QTimer::start));
    connect(look, &QTimer::timeout, this, [this, watcher]() {
        for (const QString &path : watcher->directories())
            dirLister()->updateDirectory(QUrl::fromLocalFile(path));
    });
#endif
}

bool PaneroFolderModel::isSlow(const QModelIndex &index) const
{
    const KFileItem item = itemForIndex(index);
    return !item.isNull() && item.isLocalFile() && PaneroSlowPaths::isSlowPath(item.localPath());
}

bool PaneroFolderModel::hasChildren(const QModelIndex &parent) const
{
    if (parent.isValid() && isSlow(parent))
        return rowCount(parent) > 0 || canFetchMore(parent);
    return KDirModel::hasChildren(parent);
}

QIcon PaneroFolderModel::themeIcon(const QString &name) const
{
    return QIcon::fromTheme(name);
}

QVariant PaneroFolderModel::data(const QModelIndex &index, int role) const
{
#ifndef Q_OS_WIN
    if (role == Qt::DecorationRole && index.isValid() && index.column() == Name) {
        const KFileItem item = itemForIndex(index);
        if (item.isDir()) {
            const QString special = PaneroSpecialFolders::iconName(item.localPath());
            return QVariant::fromValue(themeIcon(special.isEmpty() ? QStringLiteral("inode-directory") : special));
        }
    }
#endif
    if (index.isValid()
        && (role == Qt::DecorationRole || role == Qt::ToolTipRole || role == ChildCountRole || (role == Qt::DisplayRole && index.column() == Type))
        && isSlow(index)) {
        switch (role) {
        case Qt::DecorationRole:
            return index.column() == Name ? QVariant(QIcon::fromTheme(QStringLiteral("folder"))) : QVariant();
        case Qt::ToolTipRole:
            return itemForIndex(index).text();
        case ChildCountRole:
            return int(ChildCountUnknown);
        default:
            return i18n("Folder"); // the trees list folders only
        }
    }
    return KDirModel::data(index, role);
}

// ================================================================ the rows

QSize PaneroFolderDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QSize size = KFileItemDelegate::sizeHint(option, index);
    size.setHeight(qMax(int(RowHeight), option.fontMetrics.height() + 4));
    return size;
}

void PaneroFolderDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    KFileItemDelegate::paint(painter, option, index);
    const QRect place = iconRect(option, index);
    if (!(option.state & QStyle::State_Selected) || place.isEmpty())
        return;
    const QPalette::ColorGroup group = option.state & QStyle::State_Active ? QPalette::Active : QPalette::Inactive;
    const QIcon symbol = PaneroToolIcons::icon(QStringLiteral("document-open-folder"));
    QPixmap white = symbol.pixmap(option.widget ? option.widget->window()->windowHandle() : nullptr, place.size());
    QPainter ink(&white);
    ink.setCompositionMode(QPainter::CompositionMode_SourceIn);
    ink.fillRect(white.rect(), option.palette.color(group, QPalette::HighlightedText));
    ink.end();
    painter->fillRect(place, option.palette.color(group, QPalette::Highlight));
    painter->drawPixmap(place, white);
}

// ================================================================ the chooser's tree

namespace
{
QUrl plain(const QUrl &url)
{
    return url.adjusted(QUrl::StripTrailingSlash | QUrl::NormalizePathSegments);
}
}

PaneroFolderTree::PaneroFolderTree(QWidget *parent)
    : QTreeView(parent)
    , m_model(new PaneroFolderModel(this))
    , m_sorted(new KDirSortFilterProxyModel(this))
{
    m_model->dirLister()->setDirOnlyMode(true);
    // the file list says what cannot be read; the tree only follows it
    static_cast<KCoreDirLister *>(m_model->dirLister())->setAutoErrorHandlingEnabled(false);
    m_sorted->setSourceModel(m_model);
    m_sorted->sort(KDirModel::Name);
    setModel(m_sorted);
    for (int column = 0; column < m_model->columnCount(); ++column)
        setColumnHidden(column, column != KDirModel::Name);
    header()->hide();
    header()->setSectionResizeMode(KDirModel::Name, QHeaderView::Stretch);
    setItemDelegate(new PaneroFolderDelegate(this));
    setIconSize(QSize(IconSize, IconSize));
    setUniformRowHeights(true);
    setFrameShape(QFrame::NoFrame);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    paneroThinScrollBars(this);
    connect(this, &QTreeView::clicked, this, &PaneroFolderTree::clicked);
    connect(this, &QTreeView::activated, this, [this](const QModelIndex &index) {
        // Enter; a click was handled already
        if (plain(urlOf(index)) != plain(m_current))
            clicked(index);
    });
    connect(m_model, &KDirModel::expand, this, [this](const QModelIndex &source) {
        const QModelIndex index = m_sorted->mapFromSource(source);
        expand(index);
        if (plain(urlOf(index)) == plain(m_current)) {
            setCurrentIndex(index);
            scrollTo(index);
        }
    });
}

QUrl PaneroFolderTree::urlOf(const QModelIndex &index) const
{
    const KFileItem item = m_model->itemForIndex(m_sorted->mapToSource(index));
    return item.isNull() ? QUrl() : item.url();
}

void PaneroFolderTree::clicked(const QModelIndex &index)
{
    const QUrl url = urlOf(index);
    if (!url.isLocalFile())
        return;
    // as in the sidebar: a click on the open, unfolded folder folds it again
    if (isExpanded(index) && plain(url) == plain(m_current)) {
        collapse(index);
        return;
    }
    emit folderChosen(url.toLocalFile());
    expand(index);
}

void PaneroFolderTree::setCurrentFolder(const QString &path)
{
    const QUrl url = QUrl::fromLocalFile(path);
    if (plain(url) == plain(m_current))
        return;
    m_current = url;
    const QUrl root = PaneroPaths::homeOrDriveRoot(url);
    if (plain(root) != plain(m_root)) {
        m_root = root;
        m_model->dirLister()->openUrl(root);
    }
    // the root itself is no row; a phone's folders are only listed when the user opens
    // them in the tree (each file there is a request of its own to the phone)
    if (plain(url) == plain(m_root) || PaneroSlowPaths::isGvfsPath(path)) {
        clearSelection();
        setCurrentIndex(QModelIndex());
        return;
    }
    const QModelIndex known = m_sorted->mapFromSource(m_model->indexForUrl(url));
    if (known.isValid()) {
        setCurrentIndex(known);
        scrollTo(known);
    } else {
        clearSelection();
        m_model->expandToUrl(url);
    }
}

void PaneroFolderTree::setShowHidden(bool show)
{
    m_model->dirLister()->setShowHiddenFiles(show);
    m_model->dirLister()->emitChanges();
}

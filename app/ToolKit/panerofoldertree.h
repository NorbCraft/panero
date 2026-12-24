/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFOLDERTREE_H
#define PANEROFOLDERTREE_H

#include <KDirModel>
#include <KFileItemDelegate>

#include <QTreeView>
#include <QUrl>

class KDirSortFilterProxyModel;

/**
 * The folders of a tree, without waiting for a drive in the GUI thread. KDirModel
 * answers some questions by reading the disk there (the icon looks for a .directory
 * file, hasChildren() lists folders that were never opened, the type is read from the
 * file); on a cloud or network drive each of them freezes the window while the drive
 * is busy. They are answered from memory here. For the main window's folder tree
 * (KrFileTreeView) and the file chooser's.
 */
class PaneroFolderModel : public KDirModel
{
public:
    explicit PaneroFolderModel(QObject *parent);
    bool hasChildren(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;

protected:
    /// The theme's icon @p name (the main window also looks in its fallback themes).
    virtual QIcon themeIcon(const QString &name) const;

private:
    bool isSlow(const QModelIndex &index) const;
};

/**
 * The folder trees' rows: 24 px, and the folder shown with a white symbol (its blue icon
 * could hardly be seen on the blue row, review 10-16).
 */
class PaneroFolderDelegate : public KFileItemDelegate
{
public:
    enum { RowHeight = 24 };
    using KFileItemDelegate::KFileItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

/**
 * The file chooser's folder tree: the sidebar's, for choosing a folder only. It starts
 * at Home while the folder shown is inside Home, otherwise at the drive it is on, and
 * opens down to the folder shown. A click shows a folder's files and unfolds it.
 */
class PaneroFolderTree : public QTreeView
{
    Q_OBJECT
public:
    explicit PaneroFolderTree(QWidget *parent = nullptr);
    void setCurrentFolder(const QString &path);
    void setShowHidden(bool show);

    enum { IconSize = 16, RowHeight = 24 }; ///< as in the sidebar (KrFileTreeView)

signals:
    void folderChosen(const QString &path);

private:
    void clicked(const QModelIndex &index);
    QUrl urlOf(const QModelIndex &index) const;

    PaneroFolderModel *m_model;
    KDirSortFilterProxyModel *m_sorted;
    QUrl m_root;
    QUrl m_current;
};

#endif // PANEROFOLDERTREE_H

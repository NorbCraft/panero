/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFOLDERLIST_H
#define PANEROFOLDERLIST_H

#include <QAbstractTableModel>
#include <QCollatorSortKey>
#include <QIcon>
#include <QHash>
#include <QRegularExpression>
#include <QStringList>
#include <QVector>

#include <functional>

class QFileSystemWatcher;
class QTimer;

/**
 * One folder's files for Panero's file chooser, in the columns of the panels: Name,
 * Ext, Size, Modified. The folder is read in a worker and the details stay here, so
 * nothing looks at the disk in the GUI thread: a cloud drive or a phone that takes its
 * time never freezes a dialog (of Panero or of another program). A phone's folder is
 * listed through GIO, as in the panels. Folders on this computer are watched.
 */
class PaneroFolderList : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column { Name, Extension, Size, Modified, ColumnCount };
    struct Entry {
        QString name;
        bool dir;
        bool link;
        bool hidden;
        qint64 size;
        qint64 modified; ///< seconds since 1970; -1 unknown
        QCollatorSortKey key;
        QString extension() const;
        QString baseName() const; ///< the name without the extension column's part
    };
    explicit PaneroFolderList(QObject *parent = nullptr);

    /// Reads @p folder; listed() or failed() follows. Its files disappear at once.
    void setFolder(const QString &folder);
    QString folder() const { return m_folder; }
    bool isLoading() const { return m_loading; }
    /// Reads the folder again; what is shown stays until then.
    void reload();
    /// The folder can be written to (true on drives where asking takes a request).
    bool isWritable() const { return m_writable; }
    /// It could not be read: it is gone, or closed to the user.
    bool hasFailed() const { return m_failed; }
    /// Files that are not shown: their names are not written in the characters this computer
    /// uses (UTF-8), and Qt has no name for them.
    int unreadableNames() const { return m_unreadableNames; }

    /// Only files of these names ("*.png"); none: every file. Folders always show.
    void setPatterns(const QStringList &patterns);
    void setFoldersOnly(bool on);
    void setShowHidden(bool show);
    bool matches(const QString &name) const;
    /// Files of the folder are left out because of their names.
    bool isFiltered() const { return m_filtered; }
    bool hasEntries() const { return !m_all.isEmpty(); }

    const Entry *entry(const QModelIndex &index) const;
    /// The file or folder called @p name in the folder, shown or not.
    const Entry *find(const QString &name) const;
    QModelIndex indexOf(const QString &name) const;
    QString path(const QModelIndex &index) const;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    /// What a path is, asked in a worker; @p done runs in the GUI thread unless @p context is gone.
    struct Facts {
        bool exists = false;
        bool dir = false;
        bool parentExists = false;
        bool writable = true; ///< files can be saved in it; a file's: in its folder
        QString path; ///< absolute and clean
    };
    static void ask(const QString &path, QObject *context, const std::function<void(const Facts &)> &done);

signals:
    void listed();
    void failed(const QString &message);
    /// The folder is no longer there (its drive was removed, it was deleted).
    void gone();

private:
    void load();
    void arrange(); ///< filters and sorts m_all into m_rows
    QIcon iconFor(const Entry &entry) const;

    QString m_folder;
    QVector<Entry> m_all;
    QVector<int> m_rows;
    QRegularExpression m_patterns;
    bool m_filtered = false;
    bool m_foldersOnly = false;
    bool m_showHidden = false;
    bool m_loading = false;
    bool m_writable = true;
    bool m_failed = false;
    int m_unreadableNames = 0;
    bool m_shown = false; ///< it was read before: missing now means removed
    int m_generation = 0;
    int m_column = Name;
    Qt::SortOrder m_order = Qt::AscendingOrder;
    mutable QHash<QString, QIcon> m_icons;
    QFileSystemWatcher *m_watcher;
    QTimer *m_changed;
};

#endif // PANEROFOLDERLIST_H

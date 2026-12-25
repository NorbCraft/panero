/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofolderlist.h"

#include "../FileSystem/panerogiolisting.h"
#include "../FileSystem/paneroslowpaths.h"
#include "paneroaccess.h"
#include "../FileSystem/panerospecialfolders.h"

#include <KFormat>
#include <KLocalizedString>

#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QLocale>
#include <QMimeDatabase>
#include <QTextCodec>
#include <QTimer>
#include <QtConcurrentRun>

#include <algorithm>
#ifndef Q_OS_WIN
#include <dirent.h>
#endif

namespace
{
struct Listing {
    QVector<PaneroFolderList::Entry> entries;
    bool ok = false;
    bool exists = true;
    bool writable = true;
    int unreadableNames = 0;
};

/// QDir leaves out names that are not in the characters of the system, without a word.
int countUnreadableNames(const QString &folder)
{
    int count = 0;
#ifndef Q_OS_WIN
    DIR *names = ::opendir(QFile::encodeName(folder).constData());
    if (!names)
        return 0;
    while (const dirent *entry = ::readdir(names)) {
        QTextCodec::ConverterState state;
        QTextCodec::codecForLocale()->toUnicode(entry->d_name, int(qstrlen(entry->d_name)), &state);
        if (state.invalidChars || state.remainingChars)
            ++count;
    }
    ::closedir(names);
#else
    Q_UNUSED(folder)
#endif
    return count;
}

Listing listFolder(const QString &folder)
{
    Listing listing;
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    const auto add = [&](const QString &name, bool dir, bool link, bool hidden, qint64 size, qint64 modified) {
        listing.entries.append(PaneroFolderList::Entry{name, dir, link, hidden, size, modified, collator.sortKey(name)});
    };
    const bool slow = PaneroSlowPaths::isSlowPath(folder);
#ifndef Q_OS_WIN
    if (PaneroSlowPaths::isGvfsPath(folder)) {
        QVector<PaneroGioListing::Entry> found;
        if (PaneroGioListing::list(folder, found)) {
            for (const PaneroGioListing::Entry &entry : qAsConst(found))
                add(entry.name, entry.isDir, entry.isSymlink, entry.name.startsWith(QLatin1Char('.')), entry.size, entry.mtime);
            listing.ok = true;
            return listing;
        }
    }
#endif
    const QFileInfo info(folder);
    if (!info.isDir()) {
        listing.exists = false;
        return listing;
    }
    if (!info.isReadable())
        return listing;
    listing.writable = slow || PaneroAccess::mayAdd(folder);
    QDirIterator it(folder, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot | QDir::System);
    while (it.hasNext()) {
        it.next();
        const QFileInfo file = it.fileInfo();
        const bool dir = file.isDir();
        if (!dir && !file.isFile() && file.exists())
            continue; // sockets, devices and pipes are nothing to open
        const QDateTime modified = file.lastModified();
        add(it.fileName(), dir, file.isSymLink(), file.isHidden(), dir ? 0 : file.size(), modified.isValid() ? modified.toSecsSinceEpoch() : -1);
    }
    if (!slow)
        listing.unreadableNames = countUnreadableNames(folder);
    listing.ok = true;
    return listing;
}
}

QString PaneroFolderList::Entry::extension() const
{
    if (dir)
        return QString();
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0 || dot == name.size() - 1)
        return QString();
    // "photos.tar.gz": the panels show tar.gz
    const int tar = name.lastIndexOf(QLatin1String(".tar."), -1, Qt::CaseInsensitive);
    return name.mid((tar > 0 && tar + 4 == dot ? tar : dot) + 1);
}

QString PaneroFolderList::Entry::baseName() const
{
    const QString part = extension();
    return part.isEmpty() ? name : name.left(name.size() - part.size() - 1);
}

PaneroFolderList::PaneroFolderList(QObject *parent)
    : QAbstractTableModel(parent)
    , m_watcher(new QFileSystemWatcher(this))
    , m_changed(new QTimer(this))
{
    m_changed->setSingleShot(true);
    m_changed->setInterval(300);
    connect(m_changed, &QTimer::timeout, this, &PaneroFolderList::reload);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, m_changed, QOverload<>::of(&QTimer::start));
}

void PaneroFolderList::setFolder(const QString &folder)
{
    if (!m_watcher->directories().isEmpty())
        m_watcher->removePaths(m_watcher->directories());
    m_changed->stop();
    beginResetModel();
    m_folder = folder;
    m_all.clear();
    m_rows.clear();
    m_writable = true;
    m_failed = false;
    m_unreadableNames = 0;
    m_shown = false;
    endResetModel();
    load();
}

void PaneroFolderList::reload()
{
    load();
}

void PaneroFolderList::load()
{
    const int generation = ++m_generation;
    const QString folder = m_folder;
    m_loading = true;
    auto *watcher = new QFutureWatcher<Listing>(this);
    connect(watcher, &QFutureWatcher<Listing>::finished, this, [this, watcher, generation]() {
        watcher->deleteLater();
        if (generation != m_generation)
            return; // another folder meanwhile
        const Listing listing = watcher->result();
        m_loading = false;
        if (!listing.ok) {
            const bool shown = m_shown;
            beginResetModel();
            m_writable = false;
            m_failed = true;
            m_unreadableNames = 0;
            m_all.clear();
            m_rows.clear();
            endResetModel();
            if (!listing.exists && shown)
                emit gone();
            else
                emit failed(listing.exists ? i18n("You may not look into this folder.") : i18n("This folder is not there any more."));
            return;
        }
        beginResetModel();
        m_all = listing.entries;
        m_writable = listing.writable;
        m_failed = false;
        m_unreadableNames = listing.unreadableNames;
        m_shown = true;
        arrange();
        endResetModel();
        // watching a cloud drive or a phone would be a request of its own
        if (m_watcher->directories().isEmpty() && !PaneroSlowPaths::isSlowPath(m_folder))
            m_watcher->addPath(m_folder);
        emit listed();
    });
    watcher->setFuture(QtConcurrent::run([folder]() { return listFolder(folder); }));
}

void PaneroFolderList::arrange()
{
    m_rows.clear();
    for (int i = 0; i < m_all.size(); ++i) {
        const Entry &entry = m_all.at(i);
        if (entry.hidden && !m_showHidden)
            continue;
        if (!entry.dir && (m_foldersOnly || !matches(entry.name)))
            continue;
        m_rows.append(i);
    }
    const bool up = m_order == Qt::AscendingOrder;
    std::sort(m_rows.begin(), m_rows.end(), [this, up](int left, int right) {
        const Entry &a = m_all.at(left);
        const Entry &b = m_all.at(right);
        if (a.dir != b.dir)
            return a.dir; // folders first in either order, as in the panels
        int order = 0;
        if (m_column == Size && !a.dir)
            order = a.size < b.size ? -1 : int(a.size > b.size);
        else if (m_column == Modified)
            order = a.modified < b.modified ? -1 : int(a.modified > b.modified);
        else if (m_column == Extension)
            order = a.extension().compare(b.extension(), Qt::CaseInsensitive);
        if (order != 0)
            return up ? order < 0 : order > 0;
        order = a.key.compare(b.key);
        if (order == 0)
            order = a.name.compare(b.name);
        return m_column == Name && !up ? order > 0 : order < 0;
    });
}

void PaneroFolderList::setPatterns(const QStringList &patterns)
{
    beginResetModel();
    // one expression for all of them: a long list of names is checked quickly
    QStringList parts;
    if (!patterns.contains(QStringLiteral("*"))) {
        for (const QString &pattern : patterns)
            parts << QRegularExpression::wildcardToRegularExpression(pattern);
    }
    m_filtered = !parts.isEmpty();
    m_patterns = QRegularExpression(parts.join(QLatin1Char('|')), QRegularExpression::CaseInsensitiveOption);
    arrange();
    endResetModel();
}

void PaneroFolderList::setFoldersOnly(bool on)
{
    beginResetModel();
    m_foldersOnly = on;
    arrange();
    endResetModel();
}

void PaneroFolderList::setShowHidden(bool show)
{
    beginResetModel();
    m_showHidden = show;
    arrange();
    endResetModel();
}

bool PaneroFolderList::matches(const QString &name) const
{
    return !m_filtered || m_patterns.match(name).hasMatch();
}

const PaneroFolderList::Entry *PaneroFolderList::entry(const QModelIndex &index) const
{
    return index.isValid() && index.row() < m_rows.size() ? &m_all.at(m_rows.at(index.row())) : nullptr;
}

const PaneroFolderList::Entry *PaneroFolderList::find(const QString &name) const
{
    for (const Entry &entry : m_all) {
        if (entry.name == name)
            return &entry;
    }
    return nullptr;
}

QModelIndex PaneroFolderList::indexOf(const QString &name) const
{
    for (int row = 0; row < m_rows.size(); ++row) {
        if (m_all.at(m_rows.at(row)).name == name)
            return index(row, 0);
    }
    return QModelIndex();
}

QString PaneroFolderList::path(const QModelIndex &index) const
{
    const Entry *found = entry(index);
    return found ? QDir(m_folder).filePath(found->name) : QString();
}

int PaneroFolderList::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int PaneroFolderList::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QIcon PaneroFolderList::iconFor(const Entry &entry) const
{
    if (entry.dir) {
        QString name = PaneroSpecialFolders::iconName(QDir(m_folder).filePath(entry.name));
        if (name.isEmpty())
            name = QStringLiteral("inode-directory");
        auto known = m_icons.constFind(name);
        if (known == m_icons.constEnd())
            known = m_icons.insert(name, QIcon::fromTheme(name, QIcon::fromTheme(QStringLiteral("folder"))));
        return *known;
    }
    // by the name only: the file's content is not read
    const QString key = QLatin1Char('.') + entry.extension().toLower();
    const bool byExtension = key.size() > 1;
    auto known = byExtension ? m_icons.constFind(key) : m_icons.constEnd();
    if (known != m_icons.constEnd())
        return *known;
    const QMimeType type = QMimeDatabase().mimeTypeForFile(entry.name, QMimeDatabase::MatchExtension);
    const QIcon icon = QIcon::fromTheme(type.iconName(), QIcon::fromTheme(type.genericIconName(), QIcon::fromTheme(QStringLiteral("text-x-generic"))));
    if (byExtension)
        m_icons.insert(key, icon);
    return icon;
}

QVariant PaneroFolderList::data(const QModelIndex &index, int role) const
{
    const Entry *file = entry(index);
    if (!file)
        return QVariant();
    switch (role) {
    case Qt::DisplayRole:
        switch (index.column()) {
        case Name:
            return file->baseName();
        case Extension:
            return file->extension();
        case Size:
            return file->dir ? QStringLiteral("<DIR>") : KFormat().formatByteSize(double(file->size));
        case Modified:
            return file->modified < 0 ? QString() : QLocale().toString(QDateTime::fromSecsSinceEpoch(file->modified), QLocale::ShortFormat);
        }
        break;
    case Qt::EditRole: // typing the first letters finds a name
        return file->name;
    case Qt::DecorationRole:
        return index.column() == Name ? QVariant(iconFor(*file)) : QVariant();
    case Qt::TextAlignmentRole:
        return int(Qt::AlignVCenter | (index.column() == Size ? Qt::AlignRight : Qt::AlignLeft));
    case Qt::ToolTipRole:
        return index.column() == Name ? QVariant(file->name) : QVariant();
    case Qt::AccessibleTextRole:
        return index.column() == Name ? file->name : data(index, Qt::DisplayRole);
    }
    return QVariant();
}

QVariant PaneroFolderList::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal)
        return QVariant();
    if (role == Qt::TextAlignmentRole)
        return int(Qt::AlignVCenter | (section == Size ? Qt::AlignRight : Qt::AlignLeft));
    if (role != Qt::DisplayRole)
        return QVariant();
    switch (section) {
    case Name:
        return i18n("Name");
    case Extension:
        return i18n("Ext");
    case Size:
        return i18n("Size");
    case Modified:
        return i18n("Modified");
    }
    return QVariant();
}

Qt::ItemFlags PaneroFolderList::flags(const QModelIndex &index) const
{
    return index.isValid() ? Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemNeverHasChildren : Qt::NoItemFlags;
}

void PaneroFolderList::sort(int column, Qt::SortOrder order)
{
    beginResetModel();
    m_column = column;
    m_order = order;
    arrange();
    endResetModel();
}

void PaneroFolderList::ask(const QString &path, QObject *context, const std::function<void(const Facts &)> &done)
{
    auto *watcher = new QFutureWatcher<Facts>(context);
    QObject::connect(watcher, &QFutureWatcher<Facts>::finished, context, [watcher, done]() {
        watcher->deleteLater();
        done(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([path]() {
        Facts facts;
        facts.path = QDir::cleanPath(path);
        const QFileInfo info(facts.path);
        facts.exists = info.exists();
        facts.dir = info.isDir();
        const QFileInfo parent(info.absolutePath());
        facts.parentExists = parent.isDir();
        facts.writable = PaneroSlowPaths::isSlowPath(facts.path) || PaneroAccess::mayAdd((facts.dir ? info : parent).filePath());
        return facts;
    }));
}

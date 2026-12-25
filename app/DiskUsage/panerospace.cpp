/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerospace.h"
#include "../FileSystem/panerotrashfolders.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QVector>

#include <utility>

#ifdef Q_OS_WIN
#include <QDirIterator>
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#endif

namespace PaneroSpace
{
namespace
{
struct Pending {
    Directory *dir;
    QString path;
    bool trash; ///< part of the Trash, which @p dir stands for as a whole
};

/// Sets every folder's size below @p dir (files only; a folder's own entry is not counted).
/// @p trash: the sizes of the Trash folders, which have nothing below them in the tree.
FileSize total(Directory *dir, const QHash<const Directory *, FileSize> &trash)
{
    const auto whole = trash.constFind(dir);
    if (whole != trash.constEnd()) {
        dir->setSizes(whole.value(), whole.value());
        return whole.value();
    }
    FileSize own = 0;
    FileSize all = 0;
    for (Iterator<File> it = dir->iterator(); it != dir->end(); ++it) {
        File *file = *it;
        if (file->isDir()) {
            all += total(static_cast<Directory *>(file), trash);
        } else {
            own += file->size();
            all += file->size();
        }
    }
    dir->setSizes(all, own);
    return all;
}

/// Adds @p delta (may be negative) to the sizes of @p dir and the folders above it.
void addToSizes(Directory *dir, qint64 delta, bool ownToo)
{
    bool own = ownToo;
    for (Directory *d = dir; d; d = const_cast<Directory *>(d->parent())) {
        d->setSizes(FileSize(qint64(d->size()) + delta), own ? FileSize(qint64(d->ownSize()) + delta) : d->ownSize());
        own = false;
    }
}

#ifndef Q_OS_WIN
Skip systemFolder(const QString &path)
{
    static const QStringList system = {QStringLiteral("/proc"), QStringLiteral("/sys"), QStringLiteral("/dev"), QStringLiteral("/run")};
    return system.contains(path) ? Skip::System : Skip::OtherDrive;
}
#endif
} // namespace

Result count(const QString &folder, const Options &options, const std::atomic<bool> *stop,
             const std::function<void(const Progress &)> &progress)
{
    Result result;
    const QString rootPath = QDir::cleanPath(QDir::fromNativeSeparators(folder));
    QString name = QFileInfo(rootPath).fileName();
    if (name.isEmpty())
        name = rootPath;
    auto *root = new Directory(name, rootPath);
    Progress state;
    const auto report = [&]() {
        if (progress)
            progress(state);
    };
    const auto stopped = [stop]() { return stop && stop->load(); };

#ifndef Q_OS_WIN
    struct stat rootStat;
    if (::stat(QFile::encodeName(rootPath).constData(), &rootStat) != 0 || !S_ISDIR(rootStat.st_mode)) {
        delete root;
        result.unreadable << rootPath;
        return result;
    }
    const dev_t device = rootStat.st_dev;
    QSet<QPair<quint64, quint64>> linked; // hard-linked files seen (device, inode)
#else
    if (!QFileInfo(rootPath).isDir()) {
        delete root;
        result.unreadable << rootPath;
        return result;
    }
#endif

    QVector<Pending> pending;
    pending.append({root, rootPath, false});
    QHash<const Directory *, FileSize> trash;
    // the entries of the Trash are not part of the tree
    const auto addFile = [&](const Pending &at, const QString &entryName, FileSize size, int mode, time_t time) {
        if (at.trash)
            trash[at.dir] += size;
        else
            at.dir->append(new File(at.dir, entryName, QString(), size, mode, QString(), QString(), QString(), time, false, QString()));
        ++result.files;
        ++state.files;
        state.bytes += size;
    };
    const QString noDir; // the folder of an entry below the root: unused (fullPath walks the parents)
    const QString noText;
    while (!pending.isEmpty()) {
        if (stopped()) {
            result.stopped = true;
            break;
        }
        const Pending current = pending.takeLast();
        ++result.folders;
        ++state.folders;
        const QString prefix = current.path.endsWith(QLatin1Char('/')) ? current.path : current.path + QLatin1Char('/');
#ifndef Q_OS_WIN
        DIR *dir = ::opendir(QFile::encodeName(current.path).constData());
        if (!dir) {
            result.unreadable << current.path;
            continue;
        }
        const int fd = ::dirfd(dir);
        while (dirent *entry = ::readdir(dir)) {
            const char *raw = entry->d_name;
            if (raw[0] == '.' && (raw[1] == 0 || (raw[1] == '.' && raw[2] == 0)))
                continue;
            struct stat st;
            if (::fstatat(fd, raw, &st, AT_SYMLINK_NOFOLLOW) != 0)
                continue;
            const QString entryName = QFile::decodeName(raw);
            if (S_ISDIR(st.st_mode)) {
                const QString path = prefix + entryName;
                if (current.trash) {
                    if (st.st_dev == device)
                        pending.append({current.dir, path, true});
                    continue;
                }
                auto *sub = new Directory(current.dir, entryName, noDir, 0, st.st_mode, noText, noText, noText, st.st_mtime, false, noText);
                current.dir->append(sub);
                Skip skip = options.skip ? options.skip(path) : Skip::None;
                if (skip == Skip::None && st.st_dev != device)
                    skip = systemFolder(path);
                const bool isTrash = skip == Skip::None && PaneroTrashFolders::isTrash(path);
                if (isTrash) {
                    skip = Skip::Trash;
                    trash.insert(sub, 0);
                }
                if (skip != Skip::None)
                    result.skipped.insert(sub, skip);
                if (skip == Skip::None || isTrash)
                    pending.append({sub, path, isTrash});
            } else if (S_ISREG(st.st_mode)) {
                FileSize size = FileSize(st.st_size);
                if (st.st_nlink > 1) {
                    const QPair<quint64, quint64> id(quint64(st.st_dev), quint64(st.st_ino));
                    if (linked.contains(id))
                        size = 0; // counted where it was met first
                    else
                        linked.insert(id);
                }
                addFile(current, entryName, size, int(st.st_mode), st.st_mtime);
                if (state.files % 512 == 0) {
                    report();
                    if (stopped())
                        break;
                }
            }
            // links, sockets, pipes and devices take no space worth showing
        }
        ::closedir(dir);
#else
        if (!QFileInfo(current.path).isReadable()) {
            result.unreadable << current.path;
            continue;
        }
        QDirIterator it(current.path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        while (it.hasNext()) {
            it.next();
            const QFileInfo info = it.fileInfo();
            if (info.isSymLink() || info.isJunction()) // (a junction: the same files under another name)
                continue;
            const qint64 time = info.lastModified().toSecsSinceEpoch();
            if (info.isDir()) {
                if (current.trash) {
                    pending.append({current.dir, info.filePath(), true});
                    continue;
                }
                auto *sub = new Directory(current.dir, info.fileName(), noDir, 0, 0, noText, noText, noText, time_t(time), false, noText);
                current.dir->append(sub);
                Skip skip = options.skip ? options.skip(info.filePath()) : Skip::None;
                const bool isTrash = skip == Skip::None && PaneroTrashFolders::isTrash(info.filePath());
                if (isTrash) {
                    skip = Skip::Trash;
                    trash.insert(sub, 0);
                }
                if (skip != Skip::None)
                    result.skipped.insert(sub, skip);
                if (skip == Skip::None || isTrash)
                    pending.append({sub, info.filePath(), isTrash});
            } else if (info.isFile()) {
                addFile(current, info.fileName(), FileSize(info.size()), 0, time_t(time));
                if (state.files % 512 == 0) {
                    report();
                    if (stopped())
                        break;
                }
            }
        }
#endif
        report();
    }
    total(root, trash);
    result.root = root;
    return result;
}

void replace(Directory *placeholder, Directory *counted)
{
    auto *parent = const_cast<Directory *>(placeholder->parent());
    if (!parent || !counted)
        return;
    const qint64 delta = qint64(counted->size()) - qint64(placeholder->size());
    parent->remove(placeholder); // takes it out of the chain, does not delete it
    delete placeholder;
    parent->append(counted);
    addToSizes(parent, delta, false);
}

void remove(File *file)
{
    auto *parent = const_cast<Directory *>(file->parent());
    if (!parent)
        return;
    const qint64 size = qint64(file->size());
    const bool folder = file->isDir();
    parent->remove(file); // takes it out of the chain, does not delete it
    delete file;
    addToSizes(parent, -size, !folder);
}
} // namespace PaneroSpace

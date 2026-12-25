/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroduplicates.h"
#include "panerotrashfolders.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QSet>

#include <algorithm>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif

namespace PaneroDuplicates
{
namespace
{
bool stopped(const std::atomic<bool> *stop)
{
    return stop && stop->load();
}

/// The same file reached twice (a hard link, a folder inside another chosen one) has one identity.
QString identity(const QString &path)
{
#ifdef Q_OS_UNIX
    struct stat st;
    if (::stat(QFile::encodeName(path).constData(), &st) == 0)
        return QStringLiteral("%1:%2").arg(quint64(st.st_dev)).arg(quint64(st.st_ino));
#endif
    return QFileInfo(path).canonicalFilePath();
}

/// SHA-256 of the first @p limit bytes (all when -1); an empty result when the file cannot be read.
QByteArray hashOf(const QString &path, qint64 limit, const std::atomic<bool> *stop, const std::function<void(qint64)> &read)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QByteArray();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buffer(1024 * 1024, Qt::Uninitialized);
    qint64 left = limit < 0 ? file.size() : qMin(limit, file.size());
    while (left > 0) {
        if (stopped(stop))
            return QByteArray();
        const qint64 n = file.read(buffer.data(), qMin<qint64>(buffer.size(), left));
        if (n <= 0)
            return QByteArray();
        hash.addData(buffer.constData(), int(n));
        left -= n;
        if (read)
            read(n);
    }
    return hash.result();
}

bool largerSavingFirst(const Group &a, const Group &b)
{
    if (a.saving() != b.saving())
        return a.saving() > b.saving();
    return a.files.first().path < b.files.first().path;
}

bool byPath(const File &a, const File &b)
{
    return a.path < b.path;
}
}

Result find(const Options &options, const std::atomic<bool> *stop, const std::function<void(const Progress &)> &progress)
{
    Result result;
    Progress state;
    const auto report = [&]() {
        if (progress)
            progress(state);
    };

    // ---- 1. the files, by size
    QMap<qint64, QList<File>> bySize;
    QSet<QString> seen;
    for (const QString &rootPath : options.roots) {
        const QString root = QDir::cleanPath(rootPath);
        if ((options.skip && options.skip(root)) || PaneroTrashFolders::contains(root))
            continue;
        // one folder at a time: a skipped folder (a cloud or network mount) is never
        // listed, and hidden folders are not entered unless asked
        QDir::Filters filters = QDir::Files | QDir::NoSymLinks | QDir::NoDotAndDotDot;
        if (options.recursive)
            filters |= QDir::Dirs;
        if (options.hidden)
            filters |= QDir::Hidden;
        QStringList pending{root};
        while (!pending.isEmpty()) {
            const QString folder = pending.takeLast();
            QDirIterator it(folder, filters);
            while (it.hasNext()) {
                if (stopped(stop)) {
                    result.stopped = true;
                    return result;
                }
                const QString path = it.next();
                const QFileInfo info = it.fileInfo();
                if (info.isSymLink() || (!options.hidden && info.fileName().startsWith(QLatin1Char('.')))) // (Windows does not hide these, the panels do)
                    continue;
                if (info.isDir()) {
                    // what was thrown away is no copy: it is gone when the Trash is emptied
                    if (!PaneroTrashFolders::isTrash(path) && (!options.skip || !options.skip(path)))
                        pending.append(path);
                    continue;
                }
                if (!info.isFile() || info.size() <= 0 || !info.isReadable())
                    continue;
                const QString id = identity(path);
                if (seen.contains(id))
                    continue;
                seen.insert(id);
                File file;
                file.path = path;
                file.size = info.size();
                file.modified = info.lastModified();
                bySize[file.size].append(file);
                ++result.files;
                if (++state.files % 256 == 0)
                    report();
            }
        }
    }
    report();

    // ---- 2. the first 64 KB of files of the same size, 3. the whole file
    QList<QList<File>> candidates;
    for (auto it = bySize.constBegin(); it != bySize.constEnd(); ++it) {
        if (it.value().size() > 1)
            candidates.append(it.value());
    }
    state.phase = Progress::Comparing;
    state.files = 0;
    state.total = 0;
    for (const QList<File> &same : qAsConst(candidates)) {
        state.files += same.size();
        const qint64 size = same.first().size;
        // the first part of each, and the rest of those whose first parts are alike (estimated)
        state.total += same.size() * qMin(size, PrefixBytes) + (size > PrefixBytes ? same.size() * size : 0);
    }
    report();
    qint64 lastReport = 0;
    const auto read = [&](qint64 n) {
        state.done += n;
        if (state.done - lastReport >= 8 * 1024 * 1024) {
            lastReport = state.done;
            report();
        }
    };

    for (const QList<File> &same : qAsConst(candidates)) {
        const qint64 size = same.first().size;
        QHash<QByteArray, QList<File>> byPrefix;
        for (const File &file : same) {
            const QByteArray prefix = hashOf(file.path, PrefixBytes, stop, read);
            if (stopped(stop)) {
                result.stopped = true;
                return result;
            }
            if (prefix.isEmpty()) {
                result.unreadable << file.path;
                if (size > PrefixBytes)
                    state.total -= size;
            } else
                byPrefix[prefix].append(file);
        }
        for (auto it = byPrefix.constBegin(); it != byPrefix.constEnd(); ++it) {
            const QList<File> &alike = it.value();
            if (alike.size() < 2) {
                if (size > PrefixBytes)
                    state.total -= size; // a first part unlike the others: not read further
                continue;
            }
            QHash<QByteArray, QList<File>> byWhole;
            if (size <= PrefixBytes) {
                byWhole.insert(it.key(), alike); // the first part was the whole file
            } else {
                for (const File &file : alike) {
                    const QByteArray whole = hashOf(file.path, -1, stop, read);
                    if (stopped(stop)) {
                        result.stopped = true;
                        return result;
                    }
                    if (whole.isEmpty())
                        result.unreadable << file.path;
                    else
                        byWhole[whole].append(file);
                }
            }
            for (auto w = byWhole.constBegin(); w != byWhole.constEnd(); ++w) {
                if (w.value().size() < 2)
                    continue;
                Group group;
                group.size = size;
                group.files = w.value();
                std::sort(group.files.begin(), group.files.end(), byPath);
                result.groups.append(group);
            }
        }
    }
    std::sort(result.groups.begin(), result.groups.end(), largerSavingFirst);
    state.done = state.total;
    report();
    return result;
}
}

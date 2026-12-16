/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERODUPLICATES_H
#define PANERODUPLICATES_H

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>

/**
 * Finding duplicate files (FM-3, TOOLS-SPEC §5.3) without the window: files
 * of the same size are compared by a hash of their first 64 KB, then by a
 * SHA-256 of the whole file. Runs in the caller's thread (a worker).
 *
 * Never followed: symbolic links (files and folders). Never compared: empty
 * files, files that are not regular, and the same file reached twice (a
 * hard link, or a folder inside another chosen one): it is listed once.
 * Hidden files and folders only when asked. @p skip decides about folders
 * (Panero: cloud and network mounts are never read, D-018).
 */
namespace PaneroDuplicates
{
struct File {
    QString path;
    qint64 size = 0;
    QDateTime modified;
};

struct Group {
    qint64 size = 0; ///< of each file
    QList<File> files; ///< by path
    /// What moving all but one to the Trash frees.
    qint64 saving() const { return size * (files.size() - 1); }
};

struct Options {
    QStringList roots;
    bool recursive = true;
    bool hidden = false;
    /// True for a folder that must not be read (its files and subfolders).
    std::function<bool(const QString &folder)> skip;
};

struct Progress {
    enum Phase { Listing, Comparing } phase = Listing;
    qint64 files = 0; ///< files found so far (Listing) or files to compare (Comparing)
    qint64 done = 0;  ///< bytes read so far (Comparing)
    qint64 total = 0; ///< bytes to read (Comparing)
};

struct Result {
    QList<Group> groups; ///< the largest saving first
    qint64 files = 0;    ///< files looked at
    QStringList unreadable;
    bool stopped = false;
};

/// @p stop (may be null) is checked between files and while reading;
/// @p progress (may be empty) is called now and then from this thread.
Result find(const Options &options, const std::atomic<bool> *stop, const std::function<void(const Progress &)> &progress);

/// Bytes of the first part compared before the whole file.
constexpr qint64 PrefixBytes = 64 * 1024;
}

#endif // PANERODUPLICATES_H

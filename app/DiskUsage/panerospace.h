/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSPACE_H
#define PANEROSPACE_H

#include "filelightParts/fileTree.h"

#include <QHash>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>

/**
 * Counting what takes space (FM-6, TOOLS-SPEC §5.6) without the window: the
 * sizes of a folder's files and subfolders, as a tree the list and the radial
 * map both show. Runs in the caller's thread (a worker).
 *
 * The size counted is the file size (as the panel and Properties show it).
 * Never followed: symbolic links. A file reached twice (a hard link) counts
 * once. Hidden files count. Folders not counted (they stay in the tree, empty,
 * with their reason): the ones @p skip names (Panero: cloud and network
 * folders, D-018) and, on Linux, other drives and the system's virtual folders
 * (/proc, /sys, /dev, /run) mounted inside the folder. The Trash is counted as
 * one item: what is in it can only be put back or deleted there.
 */
namespace PaneroSpace
{
enum class Skip {
    None,
    Cloud,      ///< a cloud or network folder: counting reads it over the network
    OtherDrive, ///< another drive mounted inside the folder
    System,     ///< the system's virtual folders (never counted)
    Trash,      ///< the Trash: counted, but one item without anything below it
};

struct Options {
    /// For every folder below the root (not the root): Skip::None counts it.
    std::function<Skip(const QString &folder)> skip;
};

struct Progress {
    qint64 files = 0;
    qint64 folders = 0;
    quint64 bytes = 0;
};

struct Result {
    Directory *root = nullptr; ///< the caller owns it (null when the folder cannot be read)
    QHash<const File *, Skip> skipped; ///< folders not counted, and the Trash
    qint64 files = 0;
    qint64 folders = 0;
    QStringList unreadable; ///< folders that could not be read
    bool stopped = false;
};

/// Counts @p folder. @p stop (may be null) is checked between files;
/// @p progress (may be empty) is called now and then from this thread.
Result count(const QString &folder, const Options &options, const std::atomic<bool> *stop,
             const std::function<void(const Progress &)> &progress);

/// Puts @p counted (a folder counted on its own, its result's root) in the
/// place of @p placeholder (a folder not counted, in another tree), and
/// updates the sizes above it. Deletes @p placeholder; @p counted is owned by
/// the tree.
void replace(Directory *placeholder, Directory *counted);

/// Removes @p file from its tree (it went to the Trash) and updates the sizes
/// above it. Deletes @p file. Not for the root.
void remove(File *file);
}

#endif // PANEROSPACE_H

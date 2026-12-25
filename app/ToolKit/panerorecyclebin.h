/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERORECYCLEBIN_H
#define PANERORECYCLEBIN_H

#include <QDateTime>
#include <QString>

/**
 * Windows Recycle Bin support for "Move to Recycle Bin" and its Undo (D-022).
 *
 * Moving goes through QFile::moveToTrash (IFileOperation, as Explorer), in a worker
 * thread (PaneroRecycleJob). Undo restores exactly the items Panero recycled: the
 * recycled "$R..." item is put back at its original path after its "$I..." record
 * confirmed the original path and the deletion time; nothing else in the Recycle Bin
 * is touched. The record parser is portable (unit-tested everywhere); the file
 * operations are Windows-only.
 */
namespace PaneroRecycleBin
{
/// Contents of a "$I..." record next to a recycled "$R..." item.
struct Info {
    QString originalPath; ///< native path (backslashes)
    QDateTime deletedAt; ///< UTC
    qint64 size = 0;
};

/// One item Panero moved to the Recycle Bin.
struct Item {
    QString originalPath; ///< native path where it was
    QString recycledPath; ///< the "$R..." item (may be empty when Windows did not report it)
    QDateTime deletedAt; ///< UTC, Panero's clock when the move finished
};

/// Parses a "$I" record: version 1 (Windows Vista to 8.1) and version 2 (Windows 10 and later).
bool parseInfo(const QByteArray &data, Info *info);
/// Builds a version 2 record (for tests).
QByteArray makeInfo(const Info &info);
/// "...\$RAB12CD.txt" -> "...\$IAB12CD.txt"; empty when the name is not a recycled item.
QString infoPathFor(const QString &recycledPath);
/// Whether a record matches an item: same original path (case-insensitive, any separators)
/// and a deletion time within a few minutes of the item's.
bool matches(const Info &info, const Item &item);

/// Moves one file or folder there, as Explorer does; can take its time (worker threads).
bool moveThere(const QString &path, Item *item = nullptr);
/// Puts a copy of a file there that has @p path as its original place; the file stays. Returns
/// an empty string on success, else a message.
QString keepCopy(const QString &path, Item *item = nullptr);
/// Puts one item back. Returns an empty string on success, else a message.
/// Windows only (elsewhere it returns an error).
QString restore(const Item &item);
/// Looks in the current user's Recycle Bin folder of the item's drive for the record that
/// matches (original path + deletion time) and returns its "$R..." path, or an empty string.
/// Without a deletion time: the newest one from that place.
QString findRecycled(const Item &item);
}

#endif // PANERORECYCLEBIN_H

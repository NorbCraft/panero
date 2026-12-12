/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMPORTRULES_H
#define PANEROIMPORTRULES_H

#include <QDateTime>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>

/**
 * The rules of Import (PH-2, TOOLS-SPEC §4.1): which files are photos and
 * videos, where a device keeps them, the month folder (D-057 PH1:
 * Pictures/YYYY-MM), free names and the record of what was imported. Pure
 * functions without file access (unit-tested), except the record's file.
 */
namespace PaneroImportRules
{
enum class Kind { None, Photo, Video };

/// By the name's extension.
Kind kindOf(const QString &name);

/// The root of the device or card @p url is on ("…/gvfs/mtp:host=…",
/// "mtp:/Pixel 7", a card's mount point given in @p mounts), or an empty
/// URL when it is not one Import knows.
QUrl deviceRoot(const QUrl &url, const QStringList &mounts);

/// The device's name for texts: "vivo V2515" for gvfs's
/// "mtp:host=vivo_V2515_10AD…", "Pixel 7" for "mtp:/Pixel 7", a card's
/// folder name.
QString deviceName(const QUrl &root);

/// The removable drives among @p mountPoints: those under /media, /run/media
/// and /mnt, where the desktop mounts cards and cameras.
QStringList removableMounts(const QStringList &mountPoints);

/// "2026-03" for the month of @p when (the date taken).
QString monthFolder(const QDateTime &when);

/// @p name in @p folder, or "name (2).ext", "name (3).ext" … when @p exists
/// says the name is taken (a file there, or planned in this import).
QString freeName(const QString &name, const std::function<bool(const QString &)> &exists);

/// The record's key of a device file: its name, size and modification time.
QString recordKey(const QString &name, qint64 size, const QDateTime &modified);

/// The keys of the files imported before (a text file, one key per line).
QSet<QString> readRecord(const QString &file);
/// Adds @p keys to the record; false when it could not be written.
bool addToRecord(const QString &file, const QStringList &keys);
/// Takes @p keys out of the record again (Undo).
bool removeFromRecord(const QString &file, const QStringList &keys);
/// The record in Panero's data folder.
QString recordFile();
}

#endif // PANEROIMPORTRULES_H

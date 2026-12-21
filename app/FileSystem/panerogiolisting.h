/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROGIOLISTING_H
#define PANEROGIOLISTING_H

#include <QByteArray>
#include <QString>
#include <QVector>

/**
 * A folder inside GNOME's gvfs folder (a phone, a camera, a network share)
 * listed by GIO itself, with the `gio list` program: one request for the names
 * and their details. Through the gvfs folder every file's details are a request
 * of their own (a phone's Camera folder with 2,000 photos: about 1 s with GIO,
 * 3 s through the folder; GNOME Files lists the GIO way).
 */
namespace PaneroGioListing
{
struct Entry {
    QString name;
    bool isDir = false;
    bool isSymlink = false;
    qint64 size = 0;
    qint64 mtime = -1, atime = -1, ctime = -1;
    int mode = -1; ///< unix::mode when the device has one (a phone has none)
    int uid = -1;
    int gid = -1;
};

/// Lists @p dir (a local path inside the gvfs folder), hidden entries too, without
/// following links. False when the program is missing or could not read the
/// folder: the caller reads it the usual way then. Blocks: call it in a worker.
bool list(const QString &dir, QVector<Entry> &entries);

/// One line of `gio list -u -h -n -a …` (for the unit test).
bool parseLine(const QByteArray &line, Entry &entry);
}

#endif // PANEROGIOLISTING_H

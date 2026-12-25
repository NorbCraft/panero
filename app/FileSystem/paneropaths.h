/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPATHS_H
#define PANEROPATHS_H

#include <QUrl>

namespace PaneroPaths
{
/**
 * Root of the folder tree in "Start at Home" mode: Home while the folder is inside
 * Home, otherwise the mount point of the drive it is on (or "/"); for remote
 * locations the root of that location (scheme://host/).
 */
QUrl homeOrDriveRoot(const QUrl &url);

/// QUrl::fromUserInput() for a folder or file, without its look at a path where that
/// can wait for the network (PaneroSlowPaths::mayWait()).
QUrl fromText(const QString &text, const QString &workingFolder = QString());

/// The name of a place that is no folder of the disk ("Trash", "Lists"); of an archive
/// opened as a folder "/", because its path is a path of the disk. Empty for others.
QString placeName(const QString &scheme);

/// A folder or file of this computer as it is written for the user: "~/Pictures", and on
/// Windows as Windows writes it, "C:\\Users\\me\\Pictures".
QString local(const QString &path);

/// The other way: a place of this computer that somebody typed or pasted, "~/Pictures" or
/// "/srv", on Windows also "C:\\Data", "D:" and "\\\\server\\share". Empty when the text is
/// something else: a name, a path below the folder shown, an address.
QString typed(const QString &text);

/// @p url, or the folder of the disk that it names although it is an archive's address: the
/// folder above "krarc:/home/me/a.zip" is "krarc:/home/me", which only the disk has.
QUrl outOfArchive(const QUrl &url);

/// How a folder is written for the user, never with an address of KIO's: "~/Pictures",
/// "Trash", "~/Photos.zip/2025". Servers keep their address ("sftp://nas/Films").
QString display(const QUrl &url);
}

#endif // PANEROPATHS_H

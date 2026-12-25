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

/// The cleaned path of a local address. The top of a drive of Windows keeps its slash, "C:/":
/// "C:" alone is the folder a program is in on that drive.
QString pathOf(const QUrl &url);

/// The other way: a place of this computer that somebody typed or pasted, "~/Pictures" or
/// "/srv", on Windows also "C:\\Data", "D:" and "\\\\server\\share". Empty when the text is
/// something else: a name, a path below the folder shown, an address.
QString typed(const QString &text);

/// The folder Panero was started in: where the names on its command line begin.
QString startFolder();

/// Windows: Panero stays at the top of the disk instead of in a folder. "C:" without a slash
/// is the folder a program is in on that drive, and KIO names the drive so: the folder tree
/// took the whole drive for deleted when that folder was. And Windows lets nobody delete or
/// rename a folder that a program is in. Nothing on other systems.
void leaveStartFolder();

/// A shared folder of the network as people write it, "\\\\server\\folder", "//server/folder"
/// or "smb://server/folder". Empty for anything else, also for a server alone.
QUrl share(const QString &text);

/// @p url, or the folder of the disk that it names although it is an archive's address: the
/// folder above "krarc:/home/me/a.zip" is "krarc:/home/me", which only the disk has.
QUrl outOfArchive(const QUrl &url);

/// Where the disk is that a place is on: its top folder ("/", "/media/me/USB", "C:/"), for an
/// archive opened as a folder that of the archive. Empty for a server and other places.
QString mountPoint(const QUrl &url);

/// The name of the disk, phone, server or list that @p url is on, in the words of the user
/// and as short as a button needs; empty for a folder of the disk (mountPoint() says which).
QString shortPlace(const QUrl &url);

/// How a folder is written for the user, never with an address of KIO's: "~/Pictures",
/// "Trash", "~/Photos.zip/2025". Servers keep their address ("sftp://nas/Films").
QString display(const QUrl &url);
}

#endif // PANEROPATHS_H

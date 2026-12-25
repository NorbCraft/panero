/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERODRIVEFILTER_H
#define PANERODRIVEFILTER_H

#include <QList>
#include <QString>
#include <QUrl>

/**
 * Which mounts get a drive button (D-019). Pure functions on the mount table
 * entries (no file access), so they are cheap and testable.
 *
 * Linux mounts many system internals: snap images (squashfs on loop
 * devices), /boot, memory file systems, container layers, AppImage and
 * portal FUSE mounts. Only places people keep files on get a button.
 */
namespace PaneroDriveFilter
{
enum class Kind {
    Hidden,  ///< system internal, never a button
    Root,    ///< "/" (the System button)
    Local,   ///< a disk, partition or removable medium
    Network, ///< SMB, NFS, SSH, WebDAV ...
};

/// @p home: the user's home folder; @p paneroMount: one of Panero's own cloud
/// mounts (those get their cloud button instead).
Kind classify(const QString &mountPoint, const QString &fsType, const QString &device, const QString &home, bool paneroMount);

/// File system types that never hold user files (memory, kernel, images).
bool isSystemFsType(const QString &fsType);

/// Short label for a network mount: "share on server" when it can be told,
/// else the mount folder's name.
QString networkLabel(const QString &mountPoint, const QString &fsType, const QString &device);

/// A phone in `gio mount -li` (GNOME's gvfs, D-046/D-047).
struct GioPhone {
    QString name;      ///< gvfs' volume name: udev's model code ("V2515")
    QString uri;       ///< "mtp://vivo_V2515_10AG…/" or "afc://…"
    QString device;    ///< USB device node ("/dev/bus/usb/003/055")
};
/// The phones (MTP, AFC) in the output of `gio mount -li`.
QList<GioPhone> parseGioPhones(const QString &output);

/// The folder gvfs gives an opened phone under /run/user/<uid>/gvfs/ for its
/// activation URI: "mtp:host=vivo_V2515_10AG…". The host keeps its case
/// (QUrl::host() lowers it, and that folder does not exist).
QString gvfsFolderName(const QString &uri);
/// The entry among @p entries (the gvfs folder's) that is @p name, also when
/// only the case differs; empty when there is none.
QString findGvfsFolder(const QString &name, const QStringList &entries);

/// An address another program or the desktop gives Panero, as Panero opens it (D-069).
/// GNOME has addresses of its own: trash:///, network:///, computer:///, recent:///, and
/// a connected phone's mtp://NAME/, which is a folder below @p gvfsFolder.
/// @p workingFolder: for relative paths.
QUrl urlFromDesktop(const QString &text, const QString &workingFolder, const QString &gvfsFolder);
}

#endif // PANERODRIVEFILTER_H

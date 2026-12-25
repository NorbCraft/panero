/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSLOWPATHS_H
#define PANEROSLOWPATHS_H

#include <QString>
#include <QStringList>

#include <functional>

class QObject;

/**
 * Local paths that are really network storage: Panero's cloud drive mounts
 * (rclone, below $XDG_RUNTIME_DIR/panero-cloud or ~/.cache/panero/mounts) and
 * GNOME's gvfs network mounts. On such paths every file open or statfs is a
 * network request, so Panero avoids them while listing: file types come from
 * the extension only, free space is cached, and the next folder level is
 * listed ahead in the background.
 */
namespace PaneroSlowPaths
{
/// True for paths inside a cloud drive mount or a gvfs network mount.
bool isSlowPath(const QString &path);
/// True for paths inside GNOME's gvfs folder (phones, cameras, network shares
/// that the desktop opened): GIO lists them faster than their folder (PaneroGioListing).
bool isGvfsPath(const QString &path);
/// The mount point of a server's folder that this computer mounted itself (NFS, SMB,
/// sshfs, WebDAV: /etc/fstab, autofs or by hand) and that holds @p path, else empty.
/// On Windows a shared folder ("//server/share") or the drive letter it has ("Z:/").
/// Asks only the list of mounts and the links on the way, never the server.
QString serverMount(const QString &path);
#ifdef Q_OS_WIN
/// The size and the free space of @p mountPoint (serverMount()). Asks the server: only in a worker.
bool serverSpace(const QString &mountPoint, quint64 *size, quint64 *available);
#endif
/// A cloud drive, gvfs or a server's folder (serverMount()): looking at a file can wait
/// for the network, so the GUI thread does not. Unlike on a slow path, reading a file
/// costs no download, so thumbnails and the like are made as usual (in their workers).
bool mayWait(const QString &path);
/// Whether the server of @p mountPoint (serverMount()) answers now: a worker looks at the
/// folder, and the caller waits a fifth of a second at most. One that did not answer is
/// not asked again before it has.
bool serverAnswers(const QString &mountPoint);
/// The mount folder of a cloud drive (or gvfs mount) containing @p path, else empty.
QString mountRoot(const QString &path);
/// True for the top folder of one of Panero's own cloud drive mounts: browsing
/// a cloud never goes above it (no "..", Up stops there).
bool isCloudRoot(const QString &path);
/// Sets the process's working directory to @p path - except where mayWait():
/// chdir() there waits for the drive (a frozen window while rclone is busy,
/// e.g. downloading) and keeps the mount busy; the home folder is used then.
/// Commands Panero starts get their folder explicitly, not from this.
/// Windows: Panero is in no folder, PaneroPaths::leaveStartFolder().
void setCurrentDir(const QString &path);
/// Lists @p dirs (only names, no file access) in background threads, a few in
/// parallel, so a network file system has them ready. At most @p max folders;
/// a new call replaces folders of an earlier call that are still waiting.
void prefetchListings(const QStringList &dirs, int max = 60);

/// Asks the cloud drive holding @p dir to read the folder again from the
/// provider (in the background); @p done runs in the GUI thread afterwards,
/// unless @p context was deleted. Set by the cloud module (PaneroCloud).
using Revalidator = std::function<bool(const QString &dir, QObject *context, std::function<void()> done)>;
void setRevalidator(const Revalidator &revalidator);
/// False when no cloud drive holds @p dir (@p done is not called then).
bool revalidate(const QString &dir, QObject *context, const std::function<void()> &done);

/// The name shown for a cloud drive mount folder ("OneDrive", or the name the
/// user gave it); empty when unknown. Set by the cloud module.
using NameProvider = std::function<QString(const QString &mountRoot)>;
void setNameProvider(const NameProvider &provider);
/// Panero: a folder on a cloud drive that is not connected (Panero was closed
/// or restarted while a panel was there): the cloud backend connects it and
/// calls @p done(ok) later. Returns false when nothing needs doing.
using Mounter = std::function<bool(const QString &path, QObject *context, const std::function<void(bool)> &done)>;
void setMounter(const Mounter &mounter);
bool ensureMounted(const QString &path, QObject *context, const std::function<void(bool)> &done);
/// Panero: true when the file at @p path on a cloud drive is completely on this
/// PC already (in the cloud drive's local cache) with the expected size, so it
/// can be read without downloading. Only local files are looked at.
using LocalChecker = std::function<bool(const QString &path, qint64 expectedSize)>;
void setLocalChecker(const LocalChecker &checker);
bool isAvailableLocally(const QString &path, qint64 expectedSize);
QString displayName(const QString &mountRoot);
}

#endif // PANEROSLOWPATHS_H

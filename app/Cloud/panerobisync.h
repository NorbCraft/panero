/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROBISYNC_H
#define PANEROBISYNC_H

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

/**
 * What Panero knows about `rclone bisync` (the folders kept on this device,
 * PaneroOffline): its options, what its answers mean, and how a kept folder is
 * given up without losing what the cloud does not have. No state, no windows;
 * every function may run in a worker.
 */
namespace PaneroBisync
{
/// How changed files are recognised on a drive (`rclone backend features`).
enum class Compare {
    Unknown,   ///< the drive did not answer
    Times,     ///< size and time
    Checksums, ///< no usable times, but checksums
    Nothing,   ///< neither: a change of the same length is never seen
};
Compare compareFromFeatures(const QByteArray &json);

enum class Outcome {
    Done,
    TryAgain,       ///< no connection, a busy file …: the next run does it
    NeedsRepair,    ///< bisync lost its lists; only a resync goes on
    ManyDeleted,    ///< more than half is gone on one side: the user must say what counts
    CloudFolderMissing, ///< the folder was renamed or removed in the cloud
    WasEmpty,       ///< there was nothing at the last run: start anew (nothing can be lost)
};
struct Result {
    Outcome outcome = Outcome::TryAgain;
    bool inCloud = false; ///< ManyDeleted: gone in the cloud, not here
    int deleted = 0;      ///< ManyDeleted; 0: everything
    int total = 0;
    int conflicts = 0;    ///< files changed on both sides; both versions are kept
    bool noConnection = false; ///< TryAgain: the drive did not answer
    QString error;        ///< TryAgain: rclone's own words, short (may be empty)
};
Result parse(int exitCode, const QString &log);

struct Run {
    QString remote;
    QString pin;     ///< the folder in the drive; empty: the whole drive
    QString mirror;  ///< its copy on this device
    QString workdir; ///< bisync's lists
    QString backup;  ///< folder for replaced local files (repair, force)
    QString cloudBackup; ///< the same in the cloud, relative to the drive (repair)
    QString logFile; ///< not empty: rclone writes its log there, with every file it copied
    Compare compare = Compare::Times;
    bool resync = false; ///< the first run, or a repair
    bool repair = false; ///< both sides may have files: the newer version stays, the other is backed up
    bool force = false;  ///< the user confirmed the deletions
};
QStringList arguments(const Run &run);

/// The hidden folder in a drive that holds what a repair replaced there.
QString cloudBackupFolder();
/// Panero's own mark in the copy of a whole drive (PaneroOffline::mirrorRoot()): which sign-in it belongs to.
QString idFile();
/// A file with this name keeps a folder from being empty after the user deleted everything in it.
QString keepFile();

/// Names the log says were copied ("sub/photo.jpg").
QStringList copiedNames(const QString &log);
/// rclone's own part file ("photo.jpg.28470625.partial"), left behind when it was killed.
bool isPartFile(const QString &name);

/// A kept folder that is given up.
struct Mirror {
    QString path;
    qint64 goodRun = 0;  ///< start of the last run that went well (ms since epoch); 0: none
    qint64 firstRun = 0; ///< start of the first run, whose files all came from the cloud
    QString firstLog;    ///< its log; removed after a later run went well
    QString lists;       ///< bisync's folder with what both sides had after the last run that went well
};
struct Released {
    int deleted = 0; ///< files the cloud has too
    int toTrash = 0; ///< files it is not known to have, and links
    QString error;
};
/// What changed after the last run that went well.
struct Changes {
    bool changed = false; ///< a file was changed since that run began
    /// Files that run did not have, for example in a folder that was moved in: their own notes
    /// are old, because moving a folder changes nothing in the files. Also names rclone cannot use.
    QStringList unlisted;
};
Changes changes(const Mirror &mirror);
/// One of bisync's lists: the names in it, with the size and the time (ms since epoch).
struct Listed {
    qint64 size = -1;
    qint64 time = -1;
};
QHash<QString, Listed> readList(const QByteArray &list);
/// Deletes the files that the cloud is known to have (in bisync's lists of the last good run and
/// not changed since it began, or as the first run copied them) and moves the rest, in its
/// folders, to the Trash.
Released release(const Mirror &mirror);
}

#endif // PANEROBISYNC_H

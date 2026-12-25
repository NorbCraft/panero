/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSAFEWRITER_H
#define PANEROSAFEWRITER_H

#include <QDateTime>
#include <QSharedPointer>
#include <QString>

class QTemporaryFile;

/**
 * Writing a file in place without risking it (tool kit, TOOLS-SPEC §1.2;
 * dev/REVIEW-2026-12.md 7.5): the new content is written to a hidden file
 * next to the original, verified by the tool, flushed to the disk and then
 * renamed over the original in one step. The original's path never
 * disappears, and on any failure the original is untouched. Photos (Save,
 * Rotate) and PDF's page operations use it; the tool words the messages.
 */
namespace PaneroSafeWriter
{
/// The original as it was read: a write is refused when it has changed since.
struct Original {
    QString path;
    qint64 size = -1;
    QDateTime modified;
};

/// The state of @p path now (its canonical path; an empty path when it is missing).
Original snapshot(const QString &path);
/// The file is gone or was changed by another program since @p original was taken.
bool changed(const Original &original);
/// The file is there and its permissions say it must not be changed. (Renaming another file
/// over it would work all the same: the folder's permissions allow that.)
bool readOnly(const QString &path);

/// What has to be known before a file is changed in place, asked in one go: the drive may be
/// slow, so tools ask on a worker thread.
struct State {
    bool changed = false; ///< changed() is true: gone, or another version
    bool there = true;
    bool readOnly = false;
    QSharedPointer<QTemporaryFile> staged; ///< with @p prefix: the new file's place, null when the folder takes none
};
State look(const Original &original, const QString &prefix = QString());

/// A hidden temporary file in @p folder ("<prefix>XXXXXX"); it is removed
/// unless commit() moves it into place.
QSharedPointer<QTemporaryFile> stage(const QString &folder, const QString &prefix = QStringLiteral(".panero-"));
/// Closes a staged file for good and returns its name. QTemporaryFile::close() keeps the file
/// open, and Windows renames no file that is open; there the file has another name afterwards.
QString release(QTemporaryFile &staged);
/// Renames a finished file over @p target, or to it, in one step.
bool renameOver(const QString &staged, const QString &target);
/// Flushes a written file to the storage device (fsync).
bool syncFile(const QString &path);
/// Flushes a folder, so a rename in it is on the disk.
bool syncFolder(const QString &folder);
/// Tags, ratings and comments (user.*) and the access ACL go from @p from to @p to.
void copyAttributes(const QString &from, const QString &to);

enum class Outcome {
    Done,
    NotWritten, ///< the new file could not be flushed to the disk
    Changed, ///< the original was changed by another program
    ReadOnly, ///< the original's permissions do not allow changes
    NotReplaced, ///< the rename failed; detail says why
    Exists, ///< create(): a file of that name is there already
};

struct Commit {
    Outcome outcome = Outcome::Done;
    QString detail;
};

/// The last steps of every in-place write. The staged file must be complete
/// and verified. Flushes it, checks that the original has not changed since
/// @p original was taken and may be written, gives the staged file the original's permissions
/// and extended attributes, renames it over the original and flushes the
/// folder.
Commit commit(QTemporaryFile &staged, const Original &original);

/// Gives a staged file the permissions any new file gets (the umask): a temporary
/// file is readable by its owner only.
void giveNewFileMode(const QString &path);
/// Renames a finished file to @p target in one step, never over a file that is there, and
/// flushes the folder.
Commit giveName(const QString &staged, const QString &target);
/// The last steps of every new file: flushes the staged file, gives it normal
/// permissions and renames it to @p target, never over a file that is there.
Commit create(QTemporaryFile &staged, const QString &target);
}

#endif // PANEROSAFEWRITER_H

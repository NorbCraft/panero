/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROADMINFILES_H
#define PANEROADMINFILES_H

#include <QString>
#include <QVector>

#include <atomic>

/**
 * Windows: changes to files that only an administrator may change (D-077 W12), such as those
 * in "C:\Program Files". Panero never gets an administrator's rights and has no program that
 * runs with them: Windows' own file operation (IFileOperation, the one Explorer uses) asks
 * "Do you want to allow…" and does the step itself. Panero only names the files.
 *
 * run() blocks: for worker threads.
 */
namespace PaneroAdminFiles
{
struct Step {
    enum Kind {
        Copy, ///< path into folder, as name (empty: its own)
        Move, ///< the same
        Rename, ///< path gets name
        NewFolder, ///< name in the folder path
        Trash, ///< path to the Recycle Bin, never deleted instead
        Delete, ///< path, for good
    };
    Kind kind; // (without a default, so that C++11 takes a list in braces)
    QString path;
    QString folder;
    QString name;
};

/// A drive of this computer, not a share: its administrator has a say there.
bool isHere(const QString &path);
/// The user's own rights do not allow the steps. Quick: it looks at the files for a moment
/// only, and never at a network drive, where an administrator of this computer has no rights.
bool needed(const QVector<Step> &steps);

/// Between run() and the thread that waits for it.
struct Progress {
    std::atomic<bool> stop{false};
    std::atomic<int> percent{0};
};

struct Result {
    bool stopped = false; ///< the answer to Windows' question was No, or somebody stopped it
    QString error; ///< empty: all steps are done
    QVector<Step> back; ///< the steps that undo it, in their order; empty: it cannot be undone
};
/// Does all steps as one operation, with one question. Steps that need no administrator are
/// done without it. @p replace: a file of the same name is replaced; else Windows asks.
/// @p window: the native window the questions belong to.
Result run(const QVector<Step> &steps, bool replace, quintptr window, Progress *progress = nullptr);
}

#endif // PANEROADMINFILES_H

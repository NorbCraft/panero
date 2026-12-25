/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERORUNNINGTOOLS_H
#define PANERORUNNINGTOOLS_H

#include <QString>
#include <QStringList>

class PaneroImageViewerService;

/**
 * Photos and the tools of the Panero that runs already: a new start for a photo or a PDF
 * gives it the files, so its window opens at once and shares Undo and the Activity.
 * On Linux it answers on the session bus under the program's name (PANERO_APP_ID, objects
 * /ImageViewer and /Tools), on Windows over a named pipe (PaneroPipe).
 *
 * A running Panero that is busy (a phone, a network folder) does not hold up a new start: it
 * is first asked for a sign of life, and without one within 3 s the new process opens the
 * files itself (2026-12-22: a window waiting for a phone kept Photos away for 50 s).
 */
namespace PaneroRunningTools
{
/// No other Panero has the tools: this process answers for them from now on.
bool claim();
/// The same, or this process is next when the one that answers ends (it has a main window).
void join();
/// What to open files with; before that, whoever asks is told that nothing was opened.
void offer(PaneroImageViewerService *photos);

/// The running Panero opens @p files in the tool. @p answered: there is one, and it said whether it did.
bool open(const QString &tool, const QStringList &files, const QString &position, const QString &token, bool *answered);
bool openPhotos(const QStringList &files, const QString &token);
}

#endif // PANERORUNNINGTOOLS_H

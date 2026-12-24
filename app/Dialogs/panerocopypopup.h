/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCOPYPOPUP_H
#define PANEROCOPYPOPUP_H

#include <QList>
#include <QStringList>
#include <QUrl>

class QIcon;
class QWidget;

/**
 * The Copy and Move question (D-059 P2), the same in both modes: the folder (typed, with
 * completion, or chosen with the folder button), the recent and pinned folders as chips,
 * and Later (the queue, F2). One file can get a new name by typing a path that is not a
 * folder ("~/Target/new name.txt").
 */
namespace PaneroCopyPopup
{
struct Answer {
    /// a folder (with a trailing slash) or, for one file, the full new path; empty when
    /// cancelled
    QUrl destination;
    /// the folder it goes into when that is not there, or when only a look that takes time
    /// would tell: the caller makes it first (PaneroNewFolder); else empty
    QUrl newFolder;
    bool later = false;
};

/**
 * @param names      the items copied or moved (their names, for the heading)
 * @param folders    how many of them are folders (one file can get a new name)
 * @param suggested  the folder offered first (the other panel's; empty: the last one used)
 * @param current    the panel's folder (relative paths; not offered as a chip)
 * @param more       more folders for the chips (the panel's history)
 */
Answer ask(QWidget *parent, const QStringList &names, int folders, bool move, const QUrl &suggested, const QUrl &current,
           const QList<QUrl> &more);

/**
 * The same question for a folder only (Extract, Combine): no Later, no new file name. A
 * local folder that is not there is made. Empty when cancelled.
 * @param name  for the object name and the trace ("ui: <name> popup …")
 */
QUrl askFolder(QWidget *parent, const QString &heading, const QString &verb, const QIcon &icon, const QString &name,
               const QUrl &suggested, const QUrl &current, const QList<QUrl> &more = QList<QUrl>());

/// The folders chosen before (newest first), from "Panero" / "Recent Destinations".
QList<QUrl> recentDestinations();
void rememberDestination(const QUrl &url);
}

#endif // PANEROCOPYPOPUP_H

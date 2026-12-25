/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTRASHCOPY_H
#define PANEROTRASHCOPY_H

#include <QHash>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>

/**
 * The original kept in the Trash before a tool replaces a file (TOOLS-SPEC
 * §1.2, the safe writer): a copy goes to the Trash first, so the original's
 * path never disappears, and Panero's Undo brings the copy back. Used by
 * PDF's Pages mode and by Photos' Paste Edit to Marked Photos.
 *
 * Asynchronous (KIO jobs); the callbacks run on the GUI thread.
 */
namespace PaneroTrashCopy
{
/// Copies @p paths into the Trash in one job; the files stay where they are.
/// @p done gets an empty string, or what went wrong.
void keep(const QStringList &paths, const std::function<void(const QString &error)> &done);

/// The Trash's newest item that came from each of @p paths (KIO does not say
/// where a copy into the Trash went: the trash worker lists each item's
/// original place and deletion time). A path without one is left out.
void find(const QStringList &paths, const std::function<void(const QHash<QString, QUrl> &items)> &done);

/// Moves @p paths into the Trash; @p done gets an empty string or what went wrong, and where in
/// the Trash each one is now.
void move(const QStringList &paths, const std::function<void(const QString &error, const QHash<QString, QUrl> &items)> &done);

/// Moves @p trashed back to @p path, where nothing may be. @p done gets an empty string, or what
/// went wrong.
void bringBack(const QUrl &trashed, const QString &path, const std::function<void(const QString &error)> &done);

/// Undo: @p trashed comes back into @p path's place, in one rename (the safe
/// writer). The version it replaces goes to the Trash first, so nothing is
/// lost. @p done gets an empty string, or what went wrong.
void restore(const QUrl &trashed, const QString &path, const std::function<void(const QString &error)> &done);
}

#endif // PANEROTRASHCOPY_H

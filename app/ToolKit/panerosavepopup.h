/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSAVEPOPUP_H
#define PANEROSAVEPOPUP_H

#include "paneronewfiles.h"

#include <QList>
#include <QStringList>

#include <functional>

class QMainWindow;

/**
 * The tool kit's Save popup (TOOLS-SPEC §1.2, the PaneroPopup family; as
 * Print's Save popup, D-054 S2): a Name, filled in and selected, and
 * "Save in" (the file's folder, Documents, Desktop, the folder used last,
 * Other Folder…, which opens Panero's file chooser in the window and comes
 * back). A line says what is written; several files get numbers after the
 * name ("report 1.pdf", "report 2.pdf"). An existing file is replaced only
 * after asking. On a slow drive (phone, cloud, D-018) Panero does not look
 * at the folder: files there stay, and the new ones get a free name
 * (Result::keepExisting).
 */
namespace PaneroSavePopup
{
struct Request {
    QString title; ///< the heading: "Extract 3 Pages"
    QString action; ///< the verb: "Extract"; empty: "Save"
    QString name; ///< the suggested name, without the suffix
    QString suffix; ///< "pdf"; empty: the name as it is typed ("README")
    int count = 1; ///< the files written; more than one get numbers
    QString what; ///< what is written: "3 pages", "4 parts"
    QString fileFolder; ///< the file's own folder (listed first); empty when it cannot be written
    QString startFolder; ///< chosen at first; empty: the folder used last, or the file's folder
    QString settingsGroup; ///< the tool's settings group, for the folder used last
    bool pictures = false; ///< Pictures in the list instead of Documents (photos)
    /// File formats to choose from ("JPEG image", "jpg" …); empty: only @c suffix.
    /// The one whose suffix is @c suffix is chosen at first.
    struct Format {
        QString label;
        QString suffix;
    };
    QList<Format> formats;
    /// The name is a folder's (several new files): the files go into it, a new
    /// folder or one already there (its files stay; new ones get free names).
    bool folder = false;
};

struct Result {
    QStringList files; ///< the files to write, in order (a folder request: the folder); empty when cancelled
    QString folder;
    bool keepExisting = false; ///< a slow drive: do not replace, take a free name
    QString suffix; ///< the chosen format's suffix (Request::formats), else Request::suffix
    QStringList replaced; ///< existing files the user agreed to replace (to the Trash first)
};

/// Asks in @p window; @p done gets the answer (no files when cancelled).
/// Returns at once: Other Folder… goes through the file chooser first.
void ask(QMainWindow *window, const Request &request, const std::function<void(const Result &)> &done);

/// The names written for @p name in @p folder: "name.suffix", or "name 1.suffix" …
QStringList plannedNames(const QString &folder, const QString &name, const QString &suffix, int count);
/// "name.suffix" in @p folder, else "name (2).suffix", "name (3).suffix" …
QString freeName(const QString &folder, const QString &name, const QString &suffix);

/// The Undo of files put in place: they go to the Trash, the ones they replaced come back. What
/// did not work is said in a pop-up.
std::function<void()> undoOf(const PaneroNewFiles::Placed &placed);
}

#endif // PANEROSAVEPOPUP_H

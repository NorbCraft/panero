/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTOOLLIST_H
#define PANEROTOOLLIST_H

class QAction;
class QKeyEvent;

/**
 * A list of files that covers one panel: Find Duplicates, What Takes Space.
 *
 * The window's file keys (F2 to F8, Ctrl+C and so on) work on the active panel, which is the
 * panel beside such a list. While the list has the keyboard they must not: the blue row is in
 * the list, and F8 would take a file the user does not look at. The list says what they do.
 */
class PaneroToolList
{
public:
    virtual ~PaneroToolList() = default;

    /// F8, or the function bar's button: what Move to Trash does in this list.
    virtual void trashFromKey() = 0;
    /// Another file key: says that it works in the panels.
    virtual void fileKeyRefused() = 0;

    /// The list that has the keyboard, or nullptr.
    static PaneroToolList *focused();
    /// The panel's file action a key press belongs to, or nullptr. With the shortcuts the
    /// user has set.
    static QAction *fileAction(const QKeyEvent *event);
    static bool isFileAction(const QAction *action);
    /// Does @p action, a file action, in this list.
    void perform(const QAction *action);
};

#endif // PANEROTOOLLIST_H

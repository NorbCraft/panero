/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROWINDOWSTYLE_H
#define PANEROWINDOWSTYLE_H

class QAbstractButton;
class QWidget;

/**
 * Panero's look for the bigger windows built the classic way (Multi-Rename,
 * Synchronize Folders, Search, Settings, …; D-065): the pop-ups' design
 * (D-059) carried over. Sections are bold headings without frames, fields
 * and lists are rounded, tabs are pills, buttons are rounded and without
 * icons, the verb in the accent colour; the window gets the pop-ups'
 * margins. Behaviour and layout stay as they are. installForDialogs() (main.cpp)
 * gives it to every dialog window, so a window needs no code of its own.
 */
namespace PaneroWindowStyle
{
/// Applies the look to @p window and everything in it, also what is added
/// later. @p primary: the verb (Rename, Compare, Search, OK); the window's
/// default button when none is given.
void apply(QWidget *window, QAbstractButton *primary = nullptr);
/// A button inside the window that works like a chip (a pattern part to insert).
void makeChip(QAbstractButton *button);
/// For a window with a design of its own (Activity): installForDialogs() leaves it alone.
void keepOwnStyle(QWidget *window);
/// Gives every dialog window of the application the look when it is first shown:
/// Krusader's and KDE's windows (Settings, Synchronize Folders, Keyboard Shortcuts, …)
/// and new ones. Panero's pop-ups (PaneroPopup) have their own and are skipped.
void installForDialogs();
}

#endif // PANEROWINDOWSTYLE_H

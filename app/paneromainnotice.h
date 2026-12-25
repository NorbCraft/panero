/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMAINNOTICE_H
#define PANEROMAINNOTICE_H

class PaneroNotice;

/**
 * The short messages of the main window ("3 items moved to the Trash · Undo", "Link
 * copied"): one place over the panels, so two of them are never on top of each other.
 */
namespace PaneroMainNotice
{
/// The main window's notice; null while there is no main window.
PaneroNotice *get();
}

#endif // PANEROMAINNOTICE_H

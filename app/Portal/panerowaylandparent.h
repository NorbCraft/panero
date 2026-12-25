/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROWAYLANDPARENT_H
#define PANEROWAYLANDPARENT_H

#include <QString>

class QWindow;

/**
 * Wayland: another program's window as the parent of one of ours. The program
 * exported its window and gave the handle to the portal ("wayland:HANDLE",
 * xdg-foreign); the compositor then keeps our window above it and lets the
 * program's window wait, as with the desktop's own dialogs. A handle that is not
 * known any more, or a compositor without xdg-foreign, changes nothing.
 */
namespace PaneroWaylandParent
{
/// @p window is shown already (the compositor wants a mapped window).
void set(QWindow *window, const QString &handle);
}

#endif // PANEROWAYLANDPARENT_H

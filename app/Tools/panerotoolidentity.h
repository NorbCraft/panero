/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTOOLIDENTITY_H
#define PANEROTOOLIDENTITY_H

#include <QString>

class QWidget;

/**
 * A tool's own window identity (D-055): its windows carry the tool's app ID on Wayland
 * and its WM_CLASS on X11, so the dock and the task switcher show the tool's icon and
 * group its windows apart from Panero's. The image viewer does the same itself until it
 * moves onto the tool kit (Phase 25B).
 *
 * A small static library: the tool plugins link their own copy.
 */
namespace PaneroToolIdentity
{
/// "io.github.norbcraft.panero.pdf" for "pdf": the tool's .desktop file id.
QString desktopId(const QString &tool);

/// Shows @p window as a window of @p tool (sets the identity before the native window
/// exists, then restores the application's own).
void show(QWidget *window, const QString &tool);
}

#endif // PANEROTOOLIDENTITY_H

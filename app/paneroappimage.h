/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROAPPIMAGE_H
#define PANEROAPPIMAGE_H

class QDBusConnection;

/**
 * Panero started from its AppImage (D-045 Stage D, Linux only).
 *
 * KIO asks for passwords and certificates in kiod5, which a KDE desktop starts
 * through D-Bus. A desktop without KDE has none, so SFTP or SMB sign-ins would
 * fail without a prompt: Panero then starts the kiod5 inside the AppImage and
 * stops it when Panero ends (the AppImage is unmounted then).
 */
namespace PaneroAppImage
{
/// Panero runs from an AppImage ($APPIMAGE is set by the AppImage runtime)
bool isAppImage();
/// starts the bundled kiod5 when the session bus has none (no-op outside an AppImage)
void startHelpers(QDBusConnection &bus);
}

#endif

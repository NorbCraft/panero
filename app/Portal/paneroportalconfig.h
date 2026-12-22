/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPORTALCONFIG_H
#define PANEROPORTALCONFIG_H

#include <QString>
#include <QStringList>

#include <functional>

class QObject;

/**
 * Which program shows other programs' Open and Save dialogs (FM-8): the
 * desktop portal (xdg-desktop-portal 1.18 and later) reads it from the first
 * portals.conf it finds — the user's own folder first, a file for the desktop
 * ("gnome-portals.conf") before the general one — and takes the whole file.
 *
 * Panero's switch (Settings › Desktop Integration) writes the user's file for
 * the current desktop: a copy of the configuration in use with one line more,
 *     org.freedesktop.impl.portal.FileChooser=panero;
 * so every other portal stays as it was. Panero alone on the line: the portal
 * (1.18) does not keep a line's order but takes the first installed backend
 * in its own order, the desktop's first. When Panero is no longer installed,
 * the desktop's dialog comes back by itself. A file the user had is changed
 * in place and the line it had is kept in a comment; turning the switch off
 * puts it back (or removes the file Panero made). Nothing outside the user's
 * own configuration is changed; the portal reads the file when it starts:
 * the next sign-in, or at once when the user lets Panero restart it
 * (restartPortal()).
 */
namespace PaneroPortalConfig
{
/// The backend's name in portals.conf and its D-Bus name.
constexpr const char *Backend = "panero";
constexpr const char *ServiceName = "org.freedesktop.impl.portal.desktop.panero";

/// XDG_CURRENT_DESKTOP in lower case ("zorin", "gnome").
QStringList currentDesktops();
/// The folders the portal reads portals.conf from, in its order.
QStringList configFolders();
/// The files looked for, in order: in each folder the desktops' files, then portals.conf.
QStringList candidates(const QStringList &desktops, const QStringList &folders);
/// The configuration in use (the first candidate that exists); empty when none.
QString effectiveFile();
/// The user's file for the current desktop (the one the switch writes).
QString userFile();
/// The folder of the installed backends ("panero.portal"); XDG_DESKTOP_PORTAL_DIR in tests.
QString portalsFolder();
/// Panero's backend is installed (its panero.portal is in the portals folder).
bool isInstalled();

/// The backends for the Open and Save dialogs in a configuration's text, in order.
QStringList fileChooserBackends(const QString &text);
/// The installed backends with the dialogs that the old UseIn key gives this desktop, then gtk.
QStringList legacyFileChoosers(const QStringList &desktops);
/// The text with Panero first for the dialogs; everything else kept.
QString withPanero(const QString &text, const QStringList &fallbackWhenNone);
/// The backends the dialogs had before withPanero() (the line it replaced, else default=).
QStringList previousFileChoosers(const QString &text);
/// The text as it was before withPanero().
QString withoutPanero(const QString &text);
/// The first line of a file Panero made itself (removed when the switch is off).
QString ownMarker();

/// The switch: Panero is the first backend of the configuration in use.
bool isEnabled();
/// Turns it on or off. Returns an error to show; empty when done.
QString setEnabled(bool on);

/// Asks the user's service manager (systemd, on the session bus) to restart the
/// desktop portal, so it reads the switch now instead of at the next sign-in.
/// @p done gets an error to show, empty when the restart was started. Nothing
/// happens on a bus without the service manager (tests: a private bus).
void restartPortal(QObject *context, const std::function<void(const QString &error)> &done);

/// What panero-portal hands a request to when its own chooser cannot show it: the
/// backends of the configuration in use other than Panero, else those it had before
/// Panero, else the desktop's (UseIn), then GTK's.
QStringList fallbackBackends();
}

#endif // PANEROPORTALCONFIG_H

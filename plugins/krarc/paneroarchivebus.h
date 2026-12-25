/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROARCHIVEBUS_H
#define PANEROARCHIVEBUS_H

/**
 * How the archive worker (kio_krarc, a process of its own) asks Panero for the password of
 * an archive (D-072): over the session bus, at the Panero that started it. Its name on the
 * bus is in the worker's environment; the password itself is only in the answer. Windows has
 * no such bus: there it is the name of Panero's private pipe (PaneroPipe), and the last
 * argument of a call is the worker's process id.
 */
namespace PaneroArchiveBus
{
/// The environment variable with Panero's name on the bus.
constexpr const char NameVariable[] = "PANERO_ARCHIVE_BUS";
constexpr const char ObjectPath[] = "/Archives";
constexpr const char Interface[] = PANERO_APP_ID ".Archives";
/// Metadata of a job that nobody waits for (thumbnails): "0" when it must not ask.
constexpr const char MayAsk[] = "PaneroMayAskPassword";

/// The first value of the answer; the second one is the password.
enum Answer {
    Given = 0,
    Cancelled = 1, ///< by the user: the job ends without a message
    NotAsked = 2,  ///< it is not known, and the job may not ask
};
}

#endif // PANEROARCHIVEBUS_H

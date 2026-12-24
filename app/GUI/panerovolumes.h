/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROVOLUMES_H
#define PANEROVOLUMES_H

#include <QString>

#include <functional>

class QWidget;

/**
 * Mount, unmount and eject a drive (@p udi: its Solid volume), the one way for the drive
 * buttons, their menus, the drive list, pins and Desktop Integration: nothing waits in the
 * GUI thread, and what does not work is said with the reason (review 8-15).
 *
 * A drive with a password (LUKS) is opened by Panero itself through UDisks: Solid leaves the
 * question to a part of Plasma that other desktops do not have.
 */
namespace PaneroVolumes
{
using Done = std::function<void(const QString &folder)>;
using Failed = std::function<void(const QString &reason)>;

/// Mounts the drive when it is not, then calls @p done with its folder. A failure is shown
/// over @p parent, or given to @p failed when there is one; its text is empty when the user
/// stopped it.
void mount(const QString &udi, QWidget *parent, const Done &done = Done(), const Failed &failed = Failed());
/// Unmounts it; a drive with a password is locked again.
void unmount(const QString &udi, QWidget *parent);
/// Unmounts a disc and opens the drive.
void eject(const QString &udi, QWidget *parent);

/// The reason in the user's words; an unknown one as the system gave it.
QString explain(const QString &systemText);
}

#endif // PANEROVOLUMES_H

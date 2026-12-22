/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPINNEDFOLDERS_H
#define PANEROPINNEDFOLDERS_H

#include <QList>
#include <QPair>
#include <QString>
#include <QUrl>

/**
 * The sidebar's pinned folders (FM-4), read from Panero's settings, for every
 * place that offers the same places: the sidebar itself (PaneroNavigationDock)
 * and Panero's file chooser (the tools' Open and Save, other programs' dialogs
 * through the portal; Q8 of the owner's test of 0.11.0~dev.1). Nothing on the
 * disk is looked at.
 */
namespace PaneroPinnedFolders
{
/// The desktop's own folders the sidebar pins at first, after Home: on Linux
/// Desktop, Documents, Downloads, Pictures, Music and Videos (their names from
/// user-dirs.dirs), on Windows Desktop, Documents and Downloads; missing ones
/// are left out (a cheap check: these are local folders).
QList<QPair<QUrl, QString>> desktopFolders();
/// The pinned folders as the sidebar shows them: the saved list, or before the
/// user changed it Home and desktopFolders() without those the first-start
/// assistant left out. Drives pinned on Windows are not among the defaults here.
QList<QPair<QUrl, QString>> pinned();
}

#endif // PANEROPINNEDFOLDERS_H

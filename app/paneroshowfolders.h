/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSHOWFOLDERS_H
#define PANEROSHOWFOLDERS_H

#include "paneroinstance.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

/// The open main window shows what another program, or another start of Panero, asks for.
namespace PaneroShowFolders
{
/// A folder or file as other programs name it: a path of this system, a URL, a phone of GNOME.
QUrl toUrl(const QString &text);
/// @p folder in a tab (one that shows it already, or a new one in the active panel);
/// @p names: the items to show in it, the cursor on the first one.
void folder(const QUrl &folder, const QStringList &names = QStringList());
/// The folders of @p items, each opened once, with all its items (review 4-12, 4-13).
void items(const QList<QUrl> &items);
/// The main window to the front; @p startupId is the asking program's activation token.
void raise(const QString &startupId);
/// What another start of Panero handed over: its folders in tabs, files in their folders,
/// and the window to the front.
void show(const PaneroInstance::Launch &launch);
}

#endif // PANEROSHOWFOLDERS_H

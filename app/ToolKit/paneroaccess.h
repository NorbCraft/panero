/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROACCESS_H
#define PANEROACCESS_H

#include <QString>

/**
 * What the user may do with a file or a folder. QFileInfo::isWritable() says it on Linux; on
 * Windows it knows only the read-only mark, and "C:\Program Files" would count as writable.
 * There the system is asked: the item is opened for the change and closed again, nothing is
 * written. Not for the GUI thread when the place may be slow.
 */
namespace PaneroAccess
{
/// The content of @p file may be changed (a folder: mayAdd()).
bool mayWrite(const QString &file);
/// New files may be put in @p folder. @p folders: new folders (Windows tells them apart; in
/// "C:\" everybody may make folders, but no files).
bool mayAdd(const QString &folder, bool folders = false);
/// @p path may be renamed, moved and deleted.
bool mayRemove(const QString &path);
}

#endif // PANEROACCESS_H

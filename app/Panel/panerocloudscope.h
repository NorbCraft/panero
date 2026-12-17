/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCLOUDSCOPE_H
#define PANEROCLOUDSCOPE_H

#include <QString>
#include <QStringList>

/**
 * The folders that searches, counts and comparisons over many files never read
 * on their own (D-018): cloud drives (rclone mounts, Cloud Offline, Windows sync
 * folders) and network mounts. Used by the search (FM-2), Duplicates (FM-3) and
 * What Takes Space (FM-6).
 */
namespace PaneroCloudScope
{
/// The cloud folders now. Collect them in the GUI thread; use them in a worker.
QStringList folders();
/// True when @p folder is a network folder or inside one of @p cloud (from folders()).
/// Safe in a worker.
bool contains(const QString &folder, const QStringList &cloud);
}

#endif // PANEROCLOUDSCOPE_H

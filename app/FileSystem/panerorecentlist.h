/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERORECENTLIST_H
#define PANERORECENTLIST_H

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QSet>
#include <QString>
#include <QUrl>

/**
 * The sidebar's Recent list (FM-4, TOOLS-SPEC §5.4) without the window:
 * reading the desktop's list of recently used files (freedesktop's
 * `recently-used.xbel`, written by GTK programs, KDE's KRecentDocument and
 * the portals) and merging it with Panero's own history. Nothing here
 * touches a file; the caller reads the list file (in a worker) and checks
 * which items still exist.
 */
namespace PaneroRecentList
{
struct Item {
    QUrl url;
    bool folder = false;
    QDateTime when; ///< UTC: the last visit or change
};

/// The local items of a `recently-used.xbel` document, newest first, at most
/// @p limit. Each item's time is the newest of added, modified and visited;
/// `inode/directory` entries are folders. Broken XML gives what was read
/// before the error.
QList<Item> readXbel(const QByteArray &xml, int limit = 200);

/// What is kept of an item taken out of the list: enough to know it again, not its name.
QString mark(const QString &url);

/// @p a and @p b together, newest first, one item per URL (the newer one),
/// without @p hidden (URLs as strings, or their mark()) and without items from before
/// @p clearedAt (when valid), at most @p count.
QList<Item> merge(const QList<Item> &a, const QList<Item> &b, const QSet<QString> &hidden, const QDateTime &clearedAt, int count);
}

#endif // PANERORECENTLIST_H

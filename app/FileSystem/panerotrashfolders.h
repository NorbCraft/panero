/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTRASHFOLDERS_H
#define PANEROTRASHFOLDERS_H

#include <QDir>
#include <QStandardPaths>
#include <QString>

/**
 * The folders the Trash is made of (freedesktop.org Trash specification): the one of the home
 * folder and ".Trash" or ".Trash-<user number>" at the top of every other drive. What is in them
 * was thrown away: Find Duplicates does not count it as a copy, and What Takes Space shows
 * the Trash as one item. On Windows: "$Recycle.Bin" at the top of each drive.
 */
namespace PaneroTrashFolders
{
/// @p path is such a folder itself.
inline bool isTrash(const QString &path)
{
#ifdef Q_OS_WIN
    return path.size() == 15 && path.at(1) == QLatin1Char(':') && path.midRef(2).compare(QLatin1String("/$Recycle.Bin"), Qt::CaseInsensitive) == 0;
#else
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    const QStringRef name = path.midRef(slash + 1);
    if (name.startsWith(QLatin1String(".Trash"))) {
        const QStringRef rest = name.mid(6);
        if (rest.isEmpty())
            return true;
        if (rest.size() < 2 || rest.at(0) != QLatin1Char('-'))
            return false;
        for (int i = 1; i < rest.size(); ++i) {
            if (!rest.at(i).isDigit())
                return false;
        }
        return true;
    }
    return name == QLatin1String("Trash")
        && QDir::cleanPath(path) == QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash"));
#endif
}

/// @p path is such a folder or below one.
inline bool contains(const QString &path)
{
    for (QString at = QDir::cleanPath(path); at.size() > 1; at.truncate(at.lastIndexOf(QLatin1Char('/')))) {
        if (isTrash(at))
            return true;
    }
    return false;
}
}

#endif // PANEROTRASHFOLDERS_H

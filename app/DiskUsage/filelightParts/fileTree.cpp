/*
    SPDX-FileCopyrightText: 2004 Max Howell <max.howell@methylblue.com>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "fileTree.h"

// QtCore
#include <QString>

#include <KIO/Global>

QString
File::fullPath(const Directory *root /*= 0*/) const
{
    QString path;

    if (root == this) root = nullptr;  //prevent returning empty string when there is something we could return

    const File *d;

    for (d = this; d != root && d && d->parent() != nullptr; d = d->parent()) {
        if (!path.isEmpty())
            path = '/' + path;

        path = d->name() + path;
    }

    if (d) {
        while (d->parent())
            d = d->parent();

        if (d->directory().endsWith('/'))
            return d->directory() + path;
        else
            return d->directory() + '/' + path;
    } else
        return path;
}

QString
File::humanReadableSize() const
{
    return humanReadableSize(m_size);
}

QString
File::humanReadableSize(FileSize size)   //static
{
    return KIO::convertSize(size); // (as everywhere in Panero: MiB, not MB)
}

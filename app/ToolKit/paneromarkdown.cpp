/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromarkdown.h"

#include <QDir>

QString PaneroMarkdown::localPath(const QString &baseDir, const QUrl &url)
{
    if (url.scheme().isEmpty() && url.host().isEmpty()) {
        const QString path = url.path();
        if (path.isEmpty())
            return QString();
        return QDir::cleanPath(QDir(baseDir).absoluteFilePath(path));
    }
    if (url.isLocalFile())
        return QDir::cleanPath(url.toLocalFile());
    return QString();
}

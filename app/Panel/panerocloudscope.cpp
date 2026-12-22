/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerocloudscope.h"

#include "../FileSystem/panerocloudfiles.h"
#include "../FileSystem/paneroslowpaths.h"
#ifndef Q_OS_WIN
#include "../Cloud/panerocloud.h"
#endif

#include <QDir>
#include <QHash>

namespace PaneroCloudScope
{
QStringList folders()
{
    QStringList folders;
#ifndef Q_OS_WIN
    if (PaneroCloud *cloud = PaneroCloud::instance()) {
        const QHash<QString, QString> mounts = cloud->mountDirs();
        for (auto it = mounts.constBegin(); it != mounts.constEnd(); ++it)
            folders << it.value();
    }
    folders << QDir::homePath() + QLatin1String("/Cloud Offline");
#endif
    for (const PaneroCloudFiles::SyncRoot &root : PaneroCloudFiles::syncRoots())
        folders << root.path;
    return folders;
}

bool contains(const QString &folder, const QStringList &cloud)
{
    if (PaneroSlowPaths::isSlowPath(folder + QLatin1Char('/')))
        return true;
    for (const QString &root : cloud) {
        if (PaneroCloudFiles::isInside(folder, root))
            return true;
    }
    return false;
}
}

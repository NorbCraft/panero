/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropinnedfolders.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace PaneroPinnedFolders
{
QList<QPair<QUrl, QString>> desktopFolders()
{
    QList<QPair<QUrl, QString>> folders;
#ifdef Q_OS_WIN
    // what Explorer's Quick access offers first
    const QList<QPair<QStandardPaths::StandardLocation, QString>> places = {{QStandardPaths::DesktopLocation, i18n("Desktop")},
                                                                            {QStandardPaths::DocumentsLocation, i18n("Documents")},
                                                                            {QStandardPaths::DownloadLocation, i18n("Downloads")}};
    for (const auto &place : places) {
        const QString path = QStandardPaths::writableLocation(place.first);
        if (path.isEmpty() || !QFileInfo::exists(path))
            continue;
        folders << qMakePair(QUrl::fromLocalFile(path), place.second);
    }
#else
    // D-045 B10, FM-4: the names come from user-dirs.dirs, so they are in the user's language
    for (const auto place : {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation, QStandardPaths::DownloadLocation,
                             QStandardPaths::PicturesLocation, QStandardPaths::MusicLocation, QStandardPaths::MoviesLocation}) {
        const QString path = QStandardPaths::writableLocation(place);
        if (path.isEmpty() || QDir(path) == QDir::home() || !QFileInfo(path).isDir())
            continue;
        folders << qMakePair(QUrl::fromLocalFile(path), QFileInfo(path).fileName());
    }
#endif
    return folders;
}

QList<QPair<QUrl, QString>> pinned()
{
    QList<QPair<QUrl, QString>> pins;
    const KConfigGroup group(KSharedConfig::openConfig(), "Panero Pins");
    if (!group.hasKey("Urls")) {
        const QStringList leftOut = group.readEntry("Left Out Defaults", QStringList());
        QList<QPair<QUrl, QString>> defaults;
        defaults << qMakePair(QUrl::fromLocalFile(QDir::homePath()), i18n("Home"));
        defaults << desktopFolders();
        for (const auto &place : qAsConst(defaults)) {
            if (!leftOut.contains(place.first.toString()))
                pins << place;
        }
        return pins;
    }
    const QStringList urls = group.readEntry("Urls", QStringList());
    const QStringList labels = group.readEntry("Labels", QStringList());
    for (int i = 0; i < urls.size(); ++i) {
        const QUrl url(urls.at(i));
        if (url.isValid())
            pins << qMakePair(url, labels.value(i, url.fileName()));
    }
    return pins;
}
}

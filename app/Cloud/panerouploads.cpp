/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerouploads.h"
#include "../Dialogs/paneropopup.h"
#include "panerocloud.h"
#include "panerocloudutils.h"
#include "panerocloudwait.h"
#include "panerorclone.h"

#include <QElapsedTimer>
#include <QFuture>
#include <QtConcurrent/QtConcurrentRun>

#include <KI18n/KLocalizedString>

namespace PaneroUploads
{
namespace
{
struct Drive {
    QString id;
    QString label;
    QString cache;
};

/// Files that are only in the drives' caches; reads the caches' notes (worker).
int waitingIn(const QList<Drive> &drives)
{
    int files = 0;
    for (const Drive &drive : drives)
        files += PaneroCloudUtils::dirtyCacheEntries(drive.cache);
    return files;
}

QString texts(Before before, int part)
{
    switch (before) {
    case Before::Quit:
        return part == 0 ? i18n("Panero uploads the rest when the drive is connected the next time. Until then the files are only on this computer.")
            : part == 1  ? i18n("Wait and Quit")
                         : i18n("Quit Anyway");
    case Before::Disconnect:
        return part == 0 ? i18n("Panero uploads the rest when the drive is connected the next time. Until then the files are only on this computer.")
            : part == 1  ? i18n("Wait and Disconnect")
                         : i18n("Disconnect Anyway");
    case Before::SignOut:
        break;
    }
    return part == 0 ? i18n("Files that are not uploaded are lost when the drive is removed.")
        : part == 1  ? i18n("Wait and Sign Out")
                     : i18n("Sign Out Anyway");
}
}

Answer letFinish(QWidget *parent, const QStringList &ids, Before before)
{
    auto *cloud = PaneroCloud::instance();
    QList<Drive> drives;
    for (const QString &id : ids) {
        const PaneroCloud::Entry e = cloud->entry(id);
        if (e.isRclone() && cloud->isMounted(id) && !cloud->isConnectedElsewhere(id))
            drives << Drive{id, e.label, PaneroRclone::cacheDir(e.rcloneRemote)};
    }
    if (drives.isEmpty())
        return Answer::Uploaded;
    int files = 0;
    PaneroCloudWait::inWorker(parent, i18n("Looking for files that are not uploaded yet…"), [&]() { files = waitingIn(drives); });
    while (files > 0) {
        QStringList names;
        bool connected = false;
        for (const Drive &drive : qAsConst(drives)) {
            names << drive.label;
            connected = connected || cloud->isMounted(drive.id);
        }
        const QString heading = drives.count() == 1
            ? i18np("1 file is not uploaded to %2 yet", "%1 files are not uploaded to %2 yet", files, names.first())
            : i18np("1 file is not uploaded to your cloud drives yet", "%1 files are not uploaded to your cloud drives yet", files);
        PaneroPopup popup(parent, before == Before::SignOut ? PaneroPopup::Danger : PaneroPopup::Warning, heading, texts(before, 0));
        popup.setObjectName(QStringLiteral("paneroUploadsWait"));
        popup.addButton(i18n("Cancel"), QIcon(), 3, PaneroPopup::Cancel);
        popup.addButton(texts(before, 2), QIcon(), 2);
        if (connected) {
            popup.addButton(texts(before, 1), QIcon(), 1, PaneroPopup::Primary);
            popup.setDefaultResult(1);
        }
        const int answer = popup.run();
        if (answer != 1)
            return answer == 2 ? Answer::Anyway : Answer::Cancelled;

        PaneroCloudWait wait(parent, heading, QStringLiteral("paneroUploadsProgress"));
        QFuture<int> count;
        QElapsedTimer since;
        bool counting = false, gone = false;
        const bool ended = wait.until([&]() {
            if (counting) {
                if (!count.isFinished())
                    return false;
                counting = false;
                files = count.result();
                wait.setText(i18np("Uploading 1 file…", "Uploading %1 files…", files));
                since.start();
                if (files == 0)
                    return true;
                for (const Drive &drive : qAsConst(drives))
                    gone = gone || !cloud->isMounted(drive.id);
                return gone; // the connection dropped: nothing to wait for
            }
            if (!since.isValid() || since.elapsed() > 500) {
                counting = true;
                count = QtConcurrent::run([drives]() { return waitingIn(drives); });
            }
            return false;
        });
        if (counting)
            count.waitForFinished();
        if (!ended)
            return Answer::Cancelled;
    }
    return Answer::Uploaded;
}

Answer letFinish(QWidget *parent, Before before)
{
    QStringList ids;
    const QHash<QString, QString> mounted = PaneroCloud::instance()->mountDirs();
    for (auto it = mounted.constBegin(); it != mounted.constEnd(); ++it)
        ids << QLatin1String("rclone:") + it.key();
    return letFinish(parent, ids, before);
}
}

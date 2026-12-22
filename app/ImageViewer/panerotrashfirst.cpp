/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotrashfirst.h"

#include <KIO/CopyJob>
#include <KLocalizedString>

#include <QFileInfo>
#include <QPointer>
#include <QUrl>

void paneroTrashFirst(QObject *context, const QStringList &files, const std::function<void(const QString &error)> &then)
{
    QList<QUrl> urls;
    for (const QString &file : files) {
        if (QFileInfo::exists(file))
            urls << QUrl::fromLocalFile(file);
    }
    if (urls.isEmpty()) {
        then(QString());
        return;
    }
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: photos replacing %s", qPrintable(files.join(QLatin1Char('|'))));
    KIO::Job *job = KIO::trash(urls, KIO::HideProgressInfo);
    QPointer<QObject> guard(context);
    QObject::connect(job, &KJob::result, context, [guard, then](KJob *job) {
        if (!guard)
            return;
        then(job->error() ? i18n("The file of the same name could not be moved to the Trash, so it was not replaced.") + QLatin1Char('\n')
                                + job->errorString()
                          : QString());
    });
}

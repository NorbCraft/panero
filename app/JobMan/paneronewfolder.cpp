/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneronewfolder.h"
#include "../Dialogs/paneromessage.h"
#include "paneroadminjob.h"

#include <QFileInfo>
#include <QPointer>
#include <QWidget>

#include <KI18n/KLocalizedString>
#include <KIO/MkdirJob>
#include <KIO/StatJob>
#include <kio_version.h>

namespace
{
struct Work {
    QUrl folder;
    QPointer<QWidget> window;
    std::function<void(const QList<QUrl> &)> then;
    QList<QUrl> missing; ///< the outermost first
    QList<QUrl> made;
};

void makeNext(Work work)
{
    if (work.missing.isEmpty()) {
        work.then(work.made);
        return;
    }
    const QUrl url = work.missing.takeFirst();
    KIO::Job *job = nullptr;
#ifdef Q_OS_WIN
    if (url.isLocalFile()) { // where only an administrator may, Windows asks
        const QFileInfo folder(url.toLocalFile());
        job = PaneroAdminJob::startIfNeeded({PaneroAdminJob::Step{PaneroAdminJob::Step::NewFolder, folder.absolutePath(), QString(), folder.fileName()}}, QString());
    }
#endif
    if (!job)
        job = KIO::mkdir(url);
    QObject::connect(job, &KJob::result, [work, url](KJob *done) mutable {
        if (!done->error()) {
            work.made << url;
        } else if (done->error() == KJob::KilledJobError) { // the answer was No
            return;
        } else if (done->error() != KIO::ERR_DIR_ALREADY_EXIST) { // (somebody was faster)
            PaneroMessage::error(work.window, i18n("Panero cannot make the folder “%1”. Nothing was copied or moved.",
                                                   url.toDisplayString(QUrl::PreferLocalFile | QUrl::StripTrailingSlash)));
            return;
        }
        makeNext(work);
    });
}

void look(Work work, const QUrl &url)
{
    KIO::StatJob *job = KIO::statDetails(url, KIO::StatJob::DestinationSide, KIO::StatNoDetails, KIO::HideProgressInfo);
    QObject::connect(job, &KJob::result, [work, url](KJob *done) mutable {
        if (done->error() == KIO::ERR_DOES_NOT_EXIST) {
            work.missing.prepend(url);
            const QUrl above = url.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
            if (!above.path().isEmpty() && above != url) {
                look(work, above);
                return;
            }
        }
        // it is there, or the server does not say: the operation itself will
        makeNext(work);
    });
}
} // namespace

void PaneroNewFolder::ensure(const QUrl &folder, QWidget *window, const std::function<void(const QList<QUrl> &)> &then)
{
    Work work;
    work.folder = folder.adjusted(QUrl::StripTrailingSlash);
    work.window = window;
    work.then = then;
    look(work, work.folder);
}

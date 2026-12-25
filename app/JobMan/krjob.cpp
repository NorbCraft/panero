/*
    SPDX-FileCopyrightText: 2016-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "krjob.h"
#include "paneroadminjob.h"
#include "panerorecyclejob.h"
#include "paneroundo.h"
#include "../krglobal.h"
#include "../panerowording.h"
#include "../Dialogs/paneropopup.h"

#include <KI18n/KLocalizedString>
#include <KIO/DeleteJob>
#include <KIO/FileUndoManager>
#include <kio_version.h>
#include <KCoreAddons/KJobUiDelegate>
#include <KWidgetsAddons/KStandardGuiItem>

#include <QDebug>
#include <QTimer>

KrJob *KrJob::createCopyJob(KIO::CopyJob::CopyMode mode, const QList<QUrl> &src,
                            const QUrl &destination, KIO::JobFlags flags)
{
    return createKrCopyJob(mode, src, destination, flags);
}

KrJob *KrJob::createDeleteJob(const QList<QUrl> &urls, bool moveToTrash)
{
    const Type type = moveToTrash ? Trash : Delete;
    const bool oneFile = urls.length() == 1;
    const QString description =
        moveToTrash ? PANERO_TEXT((oneFile ? i18n("Move %1 to trash", urls.first().toDisplayString()) :
                                             i18np("Move %1 file to trash", "Move %1 files to trash", urls.length())),
                                  (oneFile ? i18n("Move %1 to the Recycle Bin", urls.first().toDisplayString(QUrl::PreferLocalFile)) :
                                             i18np("Move %1 file to the Recycle Bin", "Move %1 files to the Recycle Bin", urls.length()))) :
                      (oneFile ? i18n("Delete %1", urls.first().toDisplayString()) :
                                 i18np("Delete %1 file", "Delete %1 files", urls.length()));

    return new KrJob(type, urls, QUrl(), KIO::DefaultFlags /*dummy*/, description);
}

KrJob *KrJob::createDropJob(KIO::DropJob *dropJob, KIO::CopyJob *job)
{
    // NOTE: DrobJobs are internally recorded
    //KIO::FileUndoManager::self()->recordCopyJob(job);
    return createKrCopyJob(job->operationMode(), job->srcUrls(), job->destUrl(),
                           KIO::DefaultFlags /*dummy*/, job, dropJob);
}

KrJob *KrJob::createStartedJob(Type type, const QList<QUrl> &src, const QUrl &destination,
                               const QString &description, KIO::Job *job)
{
    return new KrJob(type, src, destination, KIO::DefaultFlags /*dummy*/, description, job);
}

KrJob *KrJob::createKrCopyJob(KIO::CopyJob::CopyMode mode, const QList<QUrl> &src,
                              const QUrl &destination, KIO::JobFlags flags, KIO::CopyJob *job,
                              KIO::DropJob *dropJob)
{
    Type type(Copy);
    QString description;
    switch (mode) {
    case KIO::CopyJob::Copy:
        type = Copy;
        description = i18n("Copy to %1", destination.toDisplayString());
        break;
    case KIO::CopyJob::Move:
        type = Move;
        description = i18n("Move to %1", destination.toDisplayString());
        break;
    case KIO::CopyJob::Link:
        type = Link;
        description = i18n("Link to %1", destination.toDisplayString());
        break;
    }

    return new KrJob(type, src, destination, flags, description, job, dropJob);
}

KrJob::KrJob(Type type, const QList<QUrl> &urls, const QUrl &dest, KIO::JobFlags flags,
             const QString &description, KIO::Job *startedJob, KIO::DropJob *dropJob)
    : m_type(type), m_urls(urls), m_dest(dest), m_flags(flags), m_description(description),
      m_job(startedJob), m_dropJob(dropJob)
{
    if (m_job) {
        connectStartedJob();
    }
}

void KrJob::start()
{
    if (m_job) {
        // job was already started
        m_job->resume();
        return;
    }

    // what only an administrator may change (Windows only; else null)
    if (KIO::Job *job = startAsAdministrator()) {
        m_job = job;
        connectStartedJob();
        emit started(m_job);
        return;
    }

    switch (m_type) {
    case Copy: {
        KIO::CopyJob *job = m_newName ? KIO::copyAs(m_urls.first(), m_dest, m_flags | KIO::HideProgressInfo)
                                      : KIO::copy(m_urls, m_dest, m_flags | KIO::HideProgressInfo);
        PaneroUndo::self()->noteMadeFolders(job, m_madeFolders); // before the recording: it takes them
        KIO::FileUndoManager::self()->recordCopyJob(job);
        m_job = job;
        break;
    }
    case Move: {
        KIO::CopyJob *job = m_newName ? KIO::moveAs(m_urls.first(), m_dest, m_flags | KIO::HideProgressInfo)
                                      : KIO::move(m_urls, m_dest, m_flags | KIO::HideProgressInfo);
        PaneroUndo::self()->noteMadeFolders(job, m_madeFolders);
        KIO::FileUndoManager::self()->recordCopyJob(job);
        m_job = job;
        break;
    }
    case Link: {
        KIO::CopyJob *job = KIO::link(m_urls, m_dest, m_flags | KIO::HideProgressInfo);
        KIO::FileUndoManager::self()->recordCopyJob(job);
        m_job = job;
        break;
    }
    case Trash: {
#ifdef Q_OS_WIN
        // Windows: KIO 5's trash worker passes "\C:\..." to SHFileOperation, which fails, and
        // reports success (kio_trash_win.cpp, doFileOp/translateError). Local files go to the
        // Recycle Bin through IFileOperation in a worker thread; Undo restores them (PaneroUndo).
        if (std::all_of(m_urls.cbegin(), m_urls.cend(), [](const QUrl &url) { return url.isLocalFile(); })) {
            m_job = new PaneroRecycleJob(m_urls);
            break;
        }
#endif
        // Panero: progress in Panero's own window (PaneroJobWindow), not KIO's
        m_job = KIO::trash(m_urls, KIO::HideProgressInfo);
        KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Trash, m_urls, QUrl("trash:/"),
                                                m_job);
        break;
    }
    case Delete:
        m_job = KIO::del(m_urls, KIO::HideProgressInfo);
        break;
    case Pack:
    case Unpack:
    case Test:
        Q_UNREACHABLE(); // made with a job that runs already
    }

    connectStartedJob();

    emit started(m_job);
}

KIO::Job *KrJob::startAsAdministrator() const
{
    switch (m_type) {
    case Copy:
        return PaneroAdminJob::startIfNeeded(PaneroAdminJob::copySteps(m_urls, m_dest, false, m_newName), i18nc("@action undo", "Und&o: Copy"),
                                             m_flags & KIO::Overwrite);
    case Move:
        return PaneroAdminJob::startIfNeeded(PaneroAdminJob::copySteps(m_urls, m_dest, true, m_newName), i18nc("@action undo", "Und&o: Move"),
                                             m_flags & KIO::Overwrite);
    case Trash:
        return PaneroAdminJob::startIfNeeded(PaneroAdminJob::removeSteps(m_urls, true), i18nc("@action undo", "Und&o: Move to Recycle Bin"));
    case Delete:
        return PaneroAdminJob::startIfNeeded(PaneroAdminJob::removeSteps(m_urls, false), QString());
    default:
        return nullptr;
    }
}

bool KrJob::trashRefused(int error)
{
#if KIO_VERSION >= QT_VERSION_CHECK(5, 240, 0)
    if (error == KIO::ERR_TRASH_NOT_AVAILABLE)
        return true;
#endif
    return error == KIO::ERR_TRASH_FILE_TOO_LARGE;
}

/// Panero (D-060 B3, upstream 6713c4132): a delete or move to the Trash that failed says
/// so in Panero's pop-up: what was not done, why in plain words (KIO's text, which may
/// name a path inside the Trash, is behind Details). Shown after the job has ended.
static void showDeleteFailed(KrJob::Type type, const QList<QUrl> &urls, int error, const QString &errorText)
{
    const int count = urls.size();
    const QString name = count == 1 ? urls.first().fileName() : QString();
    const QString folder = urls.value(0).adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash).fileName();
    const bool trash = type == KrJob::Trash;
    const QString heading = trash ? (count == 1 ? PANERO_TEXT(i18n("Could not move “%1” to the Trash", name), i18n("Could not move “%1” to the Recycle Bin", name))
                                                : PANERO_TEXT(i18np("Could not move %1 item to the Trash", "Could not move %1 items to the Trash", count), i18np("Could not move %1 item to the Recycle Bin", "Could not move %1 items to the Recycle Bin", count)))
                                  : (count == 1 ? i18n("Could not delete “%1”", name)
                                                : i18np("Could not delete %1 item", "Could not delete %1 items", count));
    QString why;
    switch (error) {
    case KIO::ERR_ACCESS_DENIED:
    case KIO::ERR_WRITE_ACCESS_DENIED:
    case KIO::ERR_CANNOT_DELETE:
    case KIO::ERR_CANNOT_RMDIR:
        why = count == 1 ? i18n("There is no permission to change “%1”, the folder it is in.", folder)
                         : i18n("There is no permission to change “%1”, the folder they are in.", folder);
        break;
    case KIO::ERR_DOES_NOT_EXIST:
        why = i18n("It is no longer there.");
        break;
    case KIO::ERR_DISK_FULL:
        why = i18n("The disk is full.");
        break;
    default:
        why = errorText;
        break;
    }
    if (count > 1)
        why += QLatin1Char(' ') + i18n("The panel shows what is still there.");
    const QString details = why == errorText ? QString() : errorText;
    QTimer::singleShot(0, krMainWindow, [heading, why, details]() {
        PaneroPopup popup(krMainWindow, PaneroPopup::Error, heading, why);
        popup.setDetails(details);
        popup.addButton(KStandardGuiItem::ok().text(), KStandardGuiItem::ok().icon(), 1, PaneroPopup::Primary);
        popup.run();
    });
}

void KrJob::connectStartedJob()
{
    // Panero: never fail silently. Progress is hidden, and deleting or trashing has no copy
    // window that shows the error, so a refused delete (for example inside an archive)
    // looked like success (D-046).
    connect(m_job, &KJob::result, this, [this](KJob *job) {
        if (job->error() && job->error() != KJob::KilledJobError) {
            qWarning() << "Panero job failed:" << job->error() << job->errorString();
            if (m_type == Delete || m_type == Trash) {
                // the Trash refused them: FileSystem asks to delete permanently instead
                if (m_type == Delete || !trashRefused(job->error()))
                    showDeleteFailed(m_type, m_urls, job->error(), job->errorString());
            }
            // the copy window, FileSystem::slotJobResult() and Activity show the others
        } else if (!job->error() && m_type == Trash) {
            PaneroUndo::self()->noteTrashed(m_urls); // the recording is connected before this
        }
    });
    connect(m_job, &KIO::Job::finished, this, [=]() {
        emit terminated(this);
        deleteLater();
    });
}

void KrJob::cancel()
{
    if (m_dropJob) { // kill the parent; killing the copy subjob does not kill the parent dropjob
        m_dropJob->kill();
    } else if (m_job) {
        m_job->kill();
    } else {
        emit terminated(this);
        deleteLater();
    }
}

void KrJob::pause()
{
    if (m_job)
        m_job->suspend();
}

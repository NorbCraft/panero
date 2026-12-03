/*
    SPDX-FileCopyrightText: 2016-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "krjob.h"
#include "panerorecyclebin.h"
#include "../panerowording.h"

#include <KI18n/KLocalizedString>
#include <KIO/DeleteJob>
#include <KIO/FileUndoManager>
#include <KCoreAddons/KJobUiDelegate>

#include <QDebug>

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

    switch (m_type) {
    case Copy: {
        KIO::CopyJob *job = KIO::copy(m_urls, m_dest, m_flags | KIO::HideProgressInfo);
        KIO::FileUndoManager::self()->recordCopyJob(job);
        m_job = job;
        break;
    }
    case Move: {
        KIO::CopyJob *job = KIO::move(m_urls, m_dest, m_flags | KIO::HideProgressInfo);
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
    }

    connectStartedJob();

    emit started(m_job);
}


void KrJob::connectStartedJob()
{
    // Panero: never fail silently. Progress is hidden, and deleting or trashing has no copy
    // window that shows the error, so a refused delete (for example inside an archive)
    // looked like success (D-046). Windows reports every failed job.
    connect(m_job, &KJob::result, this, [this](KJob *job) {
        if (job->error() && job->error() != KJob::KilledJobError) {
            qWarning() << "Panero job failed:" << job->error() << job->errorString();
#ifndef Q_OS_WIN
            if (m_type != Delete && m_type != Trash)
                return; // the copy window and Activity show the others
#endif
            if (job->uiDelegate() && !job->uiDelegate()->isAutoErrorHandlingEnabled())
                job->uiDelegate()->showErrorMessage();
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

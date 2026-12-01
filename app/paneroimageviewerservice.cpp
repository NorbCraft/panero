/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimageviewerservice.h"
#include "FileSystem/filesystem.h"
#include "FileSystem/paneroslowpaths.h"
#include "ImageViewer/paneroimageviewer.h"
#include "JobMan/krjob.h"
#include "JobMan/paneroundo.h"
#include "Panel/listpanel.h"
#include "Panel/panelfunc.h"
#include "Panel/krpanel.h"
#include "krglobal.h"
#include "krusaderview.h"

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPointer>
#include <QtConcurrentRun>

bool PaneroImageViewerService::openImages(const QStringList &files)
{
    QStringList paths;
    for (const QString &file : files) {
        if (QDir::isAbsolutePath(file) && PaneroImageViewer::supportsPath(file))
            paths.append(QDir::cleanPath(file));
    }
    paths.removeDuplicates();
    if (paths.isEmpty())
        return false;

    const QString first = paths.first();
    if (files.size() > 1 || PaneroSlowPaths::isSlowPath(first)) {
        showWindow(paths, first);
        return true;
    }

    ++m_pending;
    auto *watcher = new QFutureWatcher<QStringList>(this);
    connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher, first]() {
        --m_pending;
        const auto images = watcher->result();
        watcher->deleteLater();
        showWindow(images, first);
    });
    watcher->setFuture(QtConcurrent::run([first]() {
        const QFileInfo file(first);
        const QDir folder(file.absolutePath());
        // Avoid scanning a fast-looking symlink that leads to a cloud folder.
        if (PaneroSlowPaths::isSlowPath(folder.canonicalPath()))
            return QStringList{first};
        QStringList images;
        const auto names = folder.entryList(QDir::Files | QDir::Hidden, QDir::Name | QDir::IgnoreCase);
        for (const QString &name : names) {
            if (PaneroImageViewer::supportsPath(name))
                images.append(folder.absoluteFilePath(name));
        }
        if (!images.contains(first))
            images.append(first);
        return images;
    }));
    return true;
}

void PaneroImageViewerService::showWindow(const QStringList &paths, const QString &first)
{
    ++m_windows;
    auto *viewer = new PaneroImageViewer(paths, paths.indexOf(first));
    viewer->enableShowInManager();
    connect(viewer, &PaneroImageViewer::showInManager, this, &PaneroImageViewerService::showInManager);
    connect(viewer, &QObject::destroyed, this, [this]() { --m_windows; checkIdle(); });
    auto *undo = PaneroUndo::self();
    auto *undoAction = new QAction(undo->undoText(), viewer);
    undoAction->setShortcut(QKeySequence::Undo);
    undoAction->setEnabled(undo->isUndoAvailable());
    viewer->addAction(undoAction);
    connect(undoAction, &QAction::triggered, undo, &PaneroUndo::undo);
    connect(undo, &PaneroUndo::undoAvailable, undoAction, &QAction::setEnabled);
    connect(viewer, &PaneroImageViewer::deleteRequested, this, [this, viewer](const QString &path) {
        const QUrl url = QUrl::fromLocalFile(path);
        const bool trash = !PaneroSlowPaths::isSlowPath(path);
        const QPointer<PaneroImageViewer> alive(viewer);
        if (!ListPanelFunc::confirmImageDeletion(viewer, url.fileName(), trash)) {
            if (alive)
                alive->finishDelete(path, false);
            return;
        }
        if (!alive)
            return;
        ++m_pending;
        KrJob *job = MAIN_VIEW
            ? MAIN_VIEW->activePanel()->gui->func->files()->createDeleteJob({url}, trash)
            : KrJob::createDeleteJob({url}, trash);
        connect(job, &KrJob::terminated, this, [this, alive, path](KrJob *finishedJob) {
            --m_pending;
            KJob *result = finishedJob->kioJob();
            if (alive)
                alive->finishDelete(path, result && !result->error());
            checkIdle();
        });
        krJobMan->manageJob(job);
    });
    viewer->showViewer();
}

void PaneroImageViewerService::checkIdle()
{
    if (m_windows == 0 && m_pending == 0)
        Q_EMIT idle();
}

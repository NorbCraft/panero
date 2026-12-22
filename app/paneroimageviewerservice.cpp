/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimageviewerservice.h"
#include "FileSystem/paneroslowpaths.h"
#include "ImageViewer/paneroimageviewer.h"
#include "JobMan/krjob.h"
#include "paneroviewercontroller.h"

#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QtConcurrentRun>

bool PaneroImageViewerService::openImages(const QStringList &files)
{
    return openImagesActivated(files, QString());
}

bool PaneroImageViewerService::openImagesActivated(const QStringList &files, const QString &activationToken)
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
        showWindow(paths, first, activationToken);
        return true;
    }

    ++m_pending;
    // the videos too when Panero Player is installed (PH-1); asked here, on the GUI thread
    const bool videos = PaneroImageViewer::showsVideos();
    auto *watcher = new QFutureWatcher<QStringList>(this);
    connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher, first, activationToken]() {
        --m_pending;
        const auto images = watcher->result();
        watcher->deleteLater();
        showWindow(images, first, activationToken);
    });
    watcher->setFuture(QtConcurrent::run([first, videos]() {
        const QFileInfo file(first);
        const QDir folder(file.absolutePath());
        // Avoid scanning a fast-looking symlink that leads to a cloud folder.
        if (PaneroSlowPaths::isSlowPath(folder.canonicalPath()))
            return QStringList{first};
        QStringList images;
        const auto names = folder.entryList(QDir::Files | QDir::Hidden, QDir::Name | QDir::IgnoreCase);
        for (const QString &name : names) {
            if (PaneroImageViewer::showsPath(name, videos))
                images.append(folder.absoluteFilePath(name));
        }
        if (!images.contains(first))
            images.append(first);
        return images;
    }));
    return true;
}

void PaneroImageViewerService::showWindow(const QStringList &paths, const QString &first, const QString &activationToken)
{
    ++m_windows;
    auto *controller = PaneroViewerController::open(paths, paths.indexOf(first), nullptr, activationToken);
    connect(controller, &PaneroViewerController::showInManager, this, &PaneroImageViewerService::showInManager);
    // Stay alive until deletions started from the window have finished.
    connect(controller, &PaneroViewerController::jobStarted, this, [this](KrJob *job) {
        ++m_pending;
        connect(job, &KrJob::terminated, this, [this]() {
            --m_pending;
            checkIdle();
        });
    });
    connect(controller->window(), &QObject::destroyed, this, [this]() {
        --m_windows;
        checkIdle();
    });
}

void PaneroImageViewerService::checkIdle()
{
    if (m_windows == 0 && m_pending == 0)
        Q_EMIT idle();
}

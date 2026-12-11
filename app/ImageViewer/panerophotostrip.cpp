/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerophotostrip.h"
#include "paneroimagedecoder.h"
#include "panerothumbnailcache.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QFileInfo>
#include <QFutureWatcher>
#include <QtConcurrentRun>

void PaneroPhotoStripProvider::requestThumbnail(const QString &path, QObject *context, const std::function<void(const QImage &)> &done)
{
    // D-047: a cloud photo already completely downloaded (rclone's local cache; only
    // that cache is looked at here, not the cloud drive) is read like a local one;
    // the others are never downloaded for a thumbnail
    const bool downloaded = PaneroSlowPaths::isSlowPath(path) && PaneroSlowPaths::isAvailableLocally(path, -1);
    auto *watcher = new QFutureWatcher<QImage>(context);
    QObject::connect(watcher, &QFutureWatcher<QImage>::finished, context, [watcher, done]() {
        const QImage image = watcher->result();
        watcher->deleteLater();
        done(image);
    });
    watcher->setFuture(QtConcurrent::run([path, downloaded]() {
        // The shared cache first; a thumbnail made here is shared too.
        const QImage cached = PaneroThumbnailCache::load(path);
        if (!cached.isNull())
            return cached;
        const auto frame = PaneroImageDecoder::decode(path, QSize(PaneroThumbnailCache::Size, PaneroThumbnailCache::Size), downloaded);
        if (frame.status != PaneroImageFrame::Status::Ready)
            return QImage();
        PaneroThumbnailCache::store(path, frame.image);
        return frame.image;
    }));
}

QIcon PaneroPhotoStripProvider::placeholder(const QString &) const
{
    return QIcon::fromTheme(QStringLiteral("image-x-generic"));
}

QString PaneroPhotoStripProvider::toolTip(const QString &path) const
{
    return QFileInfo(path).fileName();
}

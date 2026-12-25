/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerophotostrip.h"
#include "paneroimagedecoder.h"
#include "paneroimageviewer.h"
#include "paneromediabar.h"
#include "panerostrip.h"
#include "panerothumbnailcache.h"
#include "../FileSystem/paneroslowpaths.h"
#include "../Tools/paneromediaview.h"

#include <QApplication>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QWidget>
#include <QtConcurrentRun>

#include <cstdio>

void PaneroPhotoStripProvider::requestThumbnail(const QString &path, QObject *context, const std::function<void(const QImage &)> &done)
{
    // D-047: a cloud photo already completely downloaded (rclone's local cache; only
    // that cache is looked at here, not the cloud drive) is read like a local one;
    // the others are never downloaded for a thumbnail
    const bool downloaded = PaneroSlowPaths::isSlowPath(path) && PaneroSlowPaths::isAvailableLocally(path, -1);
    if (PaneroImageViewer::isVideoName(path) && !PaneroImageDecoder::supportsPath(path)) {
        requestVideoThumbnail(path, context, done, !PaneroSlowPaths::isSlowPath(path) || downloaded);
        return;
    }
    using Thumbnail = QPair<QImage, QDateTime>;
    auto *watcher = new QFutureWatcher<Thumbnail>(context);
    QObject::connect(watcher, &QFutureWatcher<Thumbnail>::finished, context, [this, watcher, path, done]() {
        const Thumbnail thumbnail = watcher->result();
        watcher->deleteLater();
        if (thumbnail.second.isValid())
            m_dates.insert(path, thumbnail.second);
        done(thumbnail.first);
    });
    watcher->setFuture(QtConcurrent::run([path, downloaded]() {
        // (a cloud photo that is not on this PC is not asked for its date either)
        const QDateTime date = downloaded || !PaneroSlowPaths::isSlowPath(path) ? QFileInfo(path).lastModified() : QDateTime();
        // The shared cache first; a thumbnail made here is shared too.
        const QImage cached = PaneroThumbnailCache::load(path);
        if (!cached.isNull())
            return Thumbnail(cached, date);
        const auto frame = PaneroImageDecoder::decode(path, QSize(PaneroThumbnailCache::Size, PaneroThumbnailCache::Size), downloaded);
        if (frame.status != PaneroImageFrame::Status::Ready)
            return Thumbnail(QImage(), date);
        PaneroThumbnailCache::store(path, frame.image);
        return Thumbnail(frame.image, date);
    }));
}

bool PaneroPhotoStripProvider::isOutdated(const QString &path, const QDateTime &modified) const
{
    const QDateTime known = m_dates.value(path);
    return known.isValid() && modified.isValid() && known != modified;
}

void PaneroPhotoStripProvider::requestVideoThumbnail(const QString &path, QObject *context, const std::function<void(const QImage &)> &done,
                                                     bool readable)
{
    // PH-1: a frame from Panero Player's engine with the length on it; the
    // placeholder stays without the Player, and for a video not on this PC
    const PaneroMediaProvider *provider = readable ? PaneroImageViewer::mediaProvider() : nullptr;
    if (!provider) {
        done(QImage());
        return;
    }
    // square, as the strip shows it, so the length stays in the cell
    const auto *widget = qobject_cast<const QWidget *>(context);
    const qreal ratio = widget ? widget->devicePixelRatioF() : qApp->devicePixelRatio();
    auto *watcher = new QFutureWatcher<QImage>(context);
    QObject::connect(watcher, &QFutureWatcher<QImage>::finished, context, [watcher, done]() {
        const QImage image = watcher->result();
        watcher->deleteLater();
        done(image);
    });
    watcher->setFuture(QtConcurrent::run([provider, path, ratio]() {
        const PaneroMediaProvider::Probe probe = provider->probe(path, PaneroThumbnailCache::Size);
        const QImage image = PaneroMediaBar::squareThumbnail(probe.frame, probe.duration, PaneroStrip::cellSide(), ratio);
        if (image.isNull())
            return image;
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            fprintf(stderr, "ui: photos strip video %s length=%lld\n", qPrintable(QFileInfo(path).fileName()), static_cast<long long>(probe.duration));
        return image;
    }));
}

QIcon PaneroPhotoStripProvider::placeholder(const QString &path) const
{
    if (PaneroImageViewer::isVideoName(path) && !PaneroImageDecoder::supportsPath(path))
        return QIcon::fromTheme(QStringLiteral("video-x-generic"));
    return QIcon::fromTheme(QStringLiteral("image-x-generic"));
}

QString PaneroPhotoStripProvider::toolTip(const QString &path) const
{
    return QFileInfo(path).fileName();
}

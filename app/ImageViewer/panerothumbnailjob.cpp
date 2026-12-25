/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerothumbnailjob.h"

#include "paneroimagedecoder.h"
#include "panerothumbnailcache.h"
#include "../Tools/paneromediaview.h"
#include "../Tools/paneropagerenderer.h"

#include <QPainter>
#include <QtConcurrentMap>

namespace
{
enum class Kind { None, Photo, Media, Page };

Kind kindOf(const PaneroThumbnailJob::File &file)
{
    if (file.path.isEmpty())
        return Kind::None;
    if (PaneroImageDecoder::supportsPath(file.path))
        return Kind::Photo;
    // (".ts" is TypeScript as often as a video)
    if ((file.mime.startsWith(QLatin1String("video/")) && file.mime != QLatin1String("video/mp2t")) || file.mime.startsWith(QLatin1String("audio/")))
        return Kind::Media;
    return file.mime == QLatin1String("application/pdf") ? Kind::Page : Kind::None;
}

bool has(const QVector<PaneroThumbnailJob::File> &files, Kind kind)
{
    for (const auto &file : files) {
        if (kindOf(file) == kind)
            return true;
    }
    return false;
}

struct Task {
    PaneroThumbnailJob::File file;
    int side; ///< in the screen's pixels
    qreal ratio;
    PaneroThumbnailJob::Engines engines;
};

QImage fresh(const Task &task, Kind kind, int side)
{
    if (kind == Kind::Photo) {
        const PaneroImageFrame frame = PaneroImageDecoder::decode(task.file.path, QSize(side, side), true);
        return frame.status == PaneroImageFrame::Status::Ready ? frame.image : QImage();
    }
    if (kind == Kind::Media)
        return task.engines.media ? task.engines.media->probe(task.file.path, side).frame : QImage();
    if (!task.engines.pages)
        return QImage();
    QImage page = task.engines.pages->renderPage(task.file.path, 0, side, false).page;
    if (!page.isNull()) { // white paper on a white list: an edge
        page = page.convertToFormat(QImage::Format_RGB32).scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QPainter painter(&page);
        painter.setPen(QColor(200, 200, 200));
        painter.drawRect(page.rect().adjusted(0, 0, -1, -1));
    }
    return page;
}

/// On a worker thread.
QImage make(const Task &task)
{
    const Kind kind = kindOf(task.file);
    if (kind == Kind::None)
        return QImage();
    QImage image;
    if (task.side <= PaneroThumbnailCache::Size) {
        image = PaneroThumbnailCache::load(task.file.path);
        if (image.isNull()) {
            image = fresh(task, kind, PaneroThumbnailCache::Size);
            PaneroThumbnailCache::store(task.file.path, image);
        }
    } else {
        image = fresh(task, kind, task.side);
    }
    if (image.isNull())
        return image;
    if (qMax(image.width(), image.height()) > task.side)
        image = image.scaled(task.side, task.side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    image.setDevicePixelRatio(task.ratio);
    return image;
}
}

bool PaneroThumbnailJob::needsMedia(const QVector<File> &files)
{
    return has(files, Kind::Media);
}

bool PaneroThumbnailJob::needsPages(const QVector<File> &files)
{
    return has(files, Kind::Page);
}

PaneroThumbnailJob::PaneroThumbnailJob(const QVector<File> &files, int size, qreal ratio, const Engines &engines, QObject *parent)
    : QObject(parent)
{
    QVector<Task> tasks;
    for (const File &file : files)
        tasks.append(Task{file, qRound(size * ratio), ratio, engines});
    connect(&m_watcher, &QFutureWatcher<QImage>::resultReadyAt, this, [this](int index) {
        emit made(index, m_watcher.resultAt(index));
    });
    connect(&m_watcher, &QFutureWatcher<QImage>::finished, this, &PaneroThumbnailJob::finished);
    m_watcher.setFuture(QtConcurrent::mapped(tasks, make));
}

PaneroThumbnailJob::~PaneroThumbnailJob()
{
    m_watcher.disconnect(this);
    m_watcher.cancel();
}

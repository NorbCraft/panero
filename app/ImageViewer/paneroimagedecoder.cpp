/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagedecoder.h"
#include "paneroapng.h"

#include "../FileSystem/panerocloudfiles.h"
#include "../FileSystem/paneroslowpaths.h"

#include <KLocalizedString>
#include <QColorSpace>
#include <QFileInfo>
#include <QImageReader>
#include <QAtomicInt>
#include <QTransform>
#include <QtConcurrentRun>

#include <algorithm>

namespace
{
// Qt 5 has no QImageReader allocation limit. Check the advertised size
// before letting a plugin decode, including plugins that scale after decode.
constexpr qint64 MaxSourcePixels = 256LL * 1024 * 1024 / 8;
constexpr int MaxPreviewSide = 2048;
constexpr qint64 MaxAnimationBytes = 32LL * 1024 * 1024;
constexpr int MaxAnimationFrames = 256;

QAtomicInt decodesStarted(0);

bool isSlow(const QString &path)
{
    return PaneroSlowPaths::isSlowPath(path) || PaneroCloudFiles::avoidReading(path);
}

bool mustWaitForPermission(const QString &path)
{
    const QFileInfo info(path);
    if (isSlow(info.absoluteFilePath()))
        return true;

    const QString canonical = info.canonicalFilePath();
    return !canonical.isEmpty() && isSlow(canonical);
}

PaneroImageFrame errorFrame(const QString &message, PaneroImageFrame::Status status = PaneroImageFrame::Status::Error)
{
    PaneroImageFrame frame;
    frame.status = status;
    frame.error = message;
    return frame;
}

QImage displayFrame(QImage image, const QSize &bounds)
{
    if (image.colorSpace().isValid())
        image.convertToColorSpace(QColorSpace::SRgb);
    if (bounds.isEmpty())
        return image;
    if (image.width() > bounds.width() || image.height() > bounds.height())
        image = image.scaled(bounds, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
}

void readAnimation(QImageReader &reader, const QSize &bounds, PaneroImageFrame &frame)
{
    const int count = reader.imageCount();
    if (count == 1 || count > MaxAnimationFrames)
        return;
    const QSize limit = bounds.boundedTo(QSize(640, 480));
    const QImage first = displayFrame(frame.image, limit);
    if (count > 0 && qint64(first.sizeInBytes()) * count > MaxAnimationBytes)
        return;
    QVector<QPair<QImage, int>> images{{first, qMax(20, reader.nextImageDelay())}};
    qint64 bytes = first.sizeInBytes();
    const int loops = reader.loopCount();
    while (reader.canRead()) {
        if (images.size() >= MaxAnimationFrames)
            return;
        QImage image = reader.read();
        if (image.isNull())
            return;
        image = displayFrame(std::move(image), limit);
        bytes += image.sizeInBytes();
        if (bytes > MaxAnimationBytes)
            return;
        images.append({image, qMax(20, reader.nextImageDelay())});
    }
    if (images.size() > 1) {
        frame.animation = images;
        frame.loops = loops;
    }
}
}

PaneroImageDecoder::PaneroImageDecoder(QObject *parent)
    : QObject(parent)
{
    connect(&m_watcher, &QFutureWatcher<PaneroImageFrame>::finished, this, [this]() {
        m_running = false;
        if (m_activeGeneration != m_generation) {
            startNext();
            return;
        }
        const PaneroImageFrame frame = m_watcher.result();
        const Request completed = m_active;
        cacheFrame(completed, frame);
        startNext();
        if (!m_visible.isEmpty() && m_visible.first() == completed)
            Q_EMIT frameReady(completed.path, frame);
    });
}

bool PaneroImageDecoder::supportsPath(const QString &path)
{
    static const QList<QByteArray> formats = QImageReader::supportedImageFormats();
    const QByteArray suffix = QFileInfo(path).suffix().toLower().toLatin1();
    return suffix == QByteArrayLiteral("apng") || formats.contains(suffix);
}

int PaneroImageDecoder::decodeCount()
{
    return decodesStarted.loadAcquire();
}

bool PaneroImageDecoder::Request::operator==(const Request &other) const
{
    return path == other.path && bounds == other.bounds && allowSlowRead == other.allowSlowRead && page == other.page;
}

void PaneroImageDecoder::forget(const QString &path)
{
    m_cache.erase(std::remove_if(m_cache.begin(), m_cache.end(), [&path](const CachedFrame &entry) {
        return entry.request.path == path;
    }), m_cache.end());
}

void PaneroImageDecoder::show(const QString &path, const QSize &bounds, const QString &next,
                             const QString &previous, bool allowSlowRead, int page)
{
    ++m_generation;
    m_visible.clear();
    m_visible.append({path, bounds, allowSlowRead, page});
    if (!bounds.isEmpty() && page == 0) {
        for (const QString &neighbour : {next, previous}) {
            const Request request{neighbour, bounds, false, 0};
            if (!neighbour.isEmpty() && neighbour != path && !m_visible.contains(request))
                m_visible.append(request);
        }
    }

    m_cache.erase(std::remove_if(m_cache.begin(), m_cache.end(), [this](const CachedFrame &entry) {
        return !m_visible.contains(entry.request);
    }), m_cache.end());

    m_pending = m_visible;
    for (const CachedFrame &entry : qAsConst(m_cache))
        m_pending.removeOne(entry.request);

    const auto cached = std::find_if(m_cache.cbegin(), m_cache.cend(), [this](const CachedFrame &entry) {
        return entry.request == m_visible.first();
    });
    startNext();
    if (cached != m_cache.cend()) {
        const PaneroImageFrame frame = cached->frame;
        Q_EMIT frameReady(path, frame);
    }
}

void PaneroImageDecoder::startNext()
{
    if (m_running || m_pending.isEmpty())
        return;

    m_running = true;
    m_active = m_pending.takeFirst();
    m_activeGeneration = m_generation;
    const Request request = m_active;
    m_watcher.setFuture(QtConcurrent::run([request]() {
        return decode(request.path, request.bounds, request.allowSlowRead, request.page, !request.bounds.isEmpty());
    }));
}

void PaneroImageDecoder::cacheFrame(const Request &request, const PaneroImageFrame &frame)
{
    if (frame.status == PaneroImageFrame::Status::Ready)
        m_cache.append({request, frame});
}

PaneroImageFrame PaneroImageDecoder::decode(const QString &path, const QSize &bounds, bool allowSlowRead,
                                          int page, bool playAnimation, bool preserveProfile)
{
    if (path.isEmpty())
        return errorFrame(i18n("No image selected."));

    if (!allowSlowRead && mustWaitForPermission(path)) {
        PaneroImageFrame frame;
        frame.status = PaneroImageFrame::Status::NeedsExplicitLoad;
        return frame;
    }

    QImageReader reader(path);
    const QByteArray format = reader.format();
    const int pageCount = format == QByteArrayLiteral("tiff") || format == QByteArrayLiteral("tif")
        ? qMax(1, reader.imageCount()) : 1;
    if (page < 0 || page >= pageCount || (page > 0 && !reader.jumpToImage(page)))
        return errorFrame(i18n("This image page could not be read."));
    const QSize sourceSize = reader.size();
    if (sourceSize.isEmpty())
        return errorFrame(i18n("The image dimensions could not be read."));
    if (qint64(sourceSize.width()) * sourceSize.height() > MaxSourcePixels)
        return errorFrame(i18n("This image is too large to decode safely."), PaneroImageFrame::Status::TooLarge);

    PaneroImageFrame frame;
    const QFileInfo original(path);
    frame.sourceBytes = original.size();
    frame.sourceModified = original.lastModified();
    frame.pageCount = pageCount;
    frame.canEdit = pageCount == 1 && QFileInfo(path).suffix().compare(QStringLiteral("apng"), Qt::CaseInsensitive) != 0
        && (!reader.supportsAnimation() || reader.imageCount() == 1);
    // Qt 5's automatic quarter-turn can drop the image's colour space.
    // Keep the embedded profile with the oriented pixels for preview and export.
    reader.setAutoTransform(false);
    const auto orientation = reader.transformation();
    frame.originalSize = sourceSize;
    const bool swapsAxes = orientation & QImageIOHandler::TransformationRotate90;
    if (swapsAxes)
        frame.originalSize.transpose();

    if (!bounds.isEmpty()) {
        QSize target = sourceSize;
        QSize limit(qMin(bounds.width(), MaxPreviewSide), qMin(bounds.height(), MaxPreviewSide));
        if (swapsAxes)
            limit.transpose();
        if (target.width() > limit.width() || target.height() > limit.height()) {
            target.scale(limit, Qt::KeepAspectRatio);
            reader.setScaledSize(QSize(qMax(1, target.width()), qMax(1, target.height())));
        }
    }

    decodesStarted.fetchAndAddOrdered(1);
    if (!reader.read(&frame.image))
        return errorFrame(reader.errorString());
    if (orientation != QImageIOHandler::TransformationNone) {
        const auto colorSpace = frame.image.colorSpace();
        const auto rotate = QTransform().rotate(swapsAxes ? 90 : 0);
        const auto mirror = QTransform::fromScale(orientation & QImageIOHandler::TransformationMirror ? -1 : 1,
                                                  orientation & QImageIOHandler::TransformationFlip ? -1 : 1);
        frame.image = frame.image.transformed(mirror * rotate);
        frame.image.setColorSpace(colorSpace);
    }
    if (!preserveProfile)
        frame.image = displayFrame(std::move(frame.image), bounds);
    if (playAnimation && !bounds.isEmpty()) {
        if (reader.supportsAnimation())
            readAnimation(reader, bounds, frame);
        else if (format == QByteArrayLiteral("png"))
            loadPaneroApng(path, bounds, frame);
        if (!frame.animation.isEmpty())
            frame.canEdit = false;
    }
    frame.status = PaneroImageFrame::Status::Ready;
    return frame;
}

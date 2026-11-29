/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagedecoder.h"

#include "../FileSystem/panerocloudfiles.h"
#include "../FileSystem/paneroslowpaths.h"

#include <KLocalizedString>
#include <QColorSpace>
#include <QFileInfo>
#include <QImageReader>
#include <QtConcurrentRun>

#include <algorithm>

namespace
{
// Qt 5 has no QImageReader allocation limit. Check the advertised size
// before letting a plugin decode, including plugins that scale after decode.
constexpr qint64 MaxSourcePixels = 256LL * 1024 * 1024 / 8;
constexpr int MaxPreviewSide = 2048;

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

bool PaneroImageDecoder::Request::operator==(const Request &other) const
{
    return path == other.path && bounds == other.bounds && allowSlowRead == other.allowSlowRead;
}

void PaneroImageDecoder::show(const QString &path, const QSize &bounds, const QString &next,
                             const QString &previous, bool allowSlowRead)
{
    ++m_generation;
    m_visible.clear();
    m_visible.append({path, bounds, allowSlowRead});
    if (!bounds.isEmpty()) {
        for (const QString &neighbour : {next, previous}) {
            const Request request{neighbour, bounds, false};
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
        return decode(request.path, request.bounds, request.allowSlowRead);
    }));
}

void PaneroImageDecoder::cacheFrame(const Request &request, const PaneroImageFrame &frame)
{
    if (frame.status == PaneroImageFrame::Status::Ready)
        m_cache.append({request, frame});
}

PaneroImageFrame PaneroImageDecoder::decode(const QString &path, const QSize &bounds, bool allowSlowRead)
{
    if (path.isEmpty())
        return errorFrame(i18n("No image selected."));

    if (!allowSlowRead && mustWaitForPermission(path)) {
        PaneroImageFrame frame;
        frame.status = PaneroImageFrame::Status::NeedsExplicitLoad;
        return frame;
    }

    QImageReader reader(path);
    const QSize sourceSize = reader.size();
    if (sourceSize.isEmpty())
        return errorFrame(i18n("The image dimensions could not be read."));
    if (qint64(sourceSize.width()) * sourceSize.height() > MaxSourcePixels)
        return errorFrame(i18n("This image is too large to decode safely."), PaneroImageFrame::Status::TooLarge);

    PaneroImageFrame frame;
    reader.setAutoTransform(true);
    frame.originalSize = sourceSize;
    const bool swapsAxes = reader.transformation() & QImageIOHandler::TransformationRotate90;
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

    if (!reader.read(&frame.image))
        return errorFrame(reader.errorString());
    if (frame.image.colorSpace().isValid())
        frame.image.convertToColorSpace(QColorSpace::SRgb);
    if (!bounds.isEmpty()) {
        const auto displayFormat = frame.image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32;
        frame.image = frame.image.convertToFormat(displayFormat);
    }
    frame.status = PaneroImageFrame::Status::Ready;
    return frame;
}

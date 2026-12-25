/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagedecoder.h"
#include "paneroapng.h"
#include "../ToolKit/paneroimagefile.h"

#include "../FileSystem/panerocloudfiles.h"
#include "../FileSystem/paneroslowpaths.h"

#include <KLocalizedString>
#include <QColorSpace>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QAtomicInteger>
#include <QTransform>
#include <QtEndian>
#include <QtConcurrentRun>

#include <algorithm>
#include <cmath>

namespace
{
// Qt 5 has no QImageReader allocation limit, so the decoder checks the
// memory of the decoded image before letting a plugin read it. 1 GiB holds
// a 268-megapixel photo at 4 bytes per pixel (dev/REVIEW-2026-12.md C1).
constexpr qint64 DefaultDecodeBudget = 1024LL * 1024 * 1024;
// Previews follow the displayed size in device pixels (4K and HiDPI screens).
constexpr int MaxPreviewSide = 4096;
constexpr qint64 MaxAnimationBytes = 32LL * 1024 * 1024;
constexpr int MaxAnimationFrames = 256;
// Pictures whose size is only known when they are read
constexpr qint64 MaxUnmeasuredBytes = 64LL * 1024 * 1024;

QAtomicInteger<qint64> decodeBudgetBytes(DefaultDecodeBudget);
QAtomicInt decodesStarted(0);

qint64 decodedBytes(const QSize &size, int bytesPerPixel)
{
    return qint64(size.width()) * size.height() * bytesPerPixel;
}

int bytesPerPixel(const QImageReader &reader)
{
    const QImage::Format format = reader.imageFormat();
    if (format == QImage::Format_Invalid)
        return 4;
    return qMax(4, QImage::toPixelFormat(format).bitsPerPixel() / 8);
}

/// True when the codec allocates only the reduced size: libjpeg scales by
/// 1/2, 1/4 or 1/8 while decoding and SVG renders at the target size. Other
/// handlers, such as Qt's PNG reader, accept a scaled size but decode every
/// pixel first, so their full size counts against the budget.
bool decodesAtReducedSize(const QByteArray &format)
{
    return format == QByteArrayLiteral("jpeg") || format == QByteArrayLiteral("jpg")
        || format == QByteArrayLiteral("svg") || format == QByteArrayLiteral("svgz");
}

/// The largest size with the aspect of @p size whose pixels fit @p budget.
QSize fitBudget(const QSize &size, int bytesPerPixel, qint64 budget)
{
    const double scale = std::sqrt(double(budget) / double(decodedBytes(size, bytesPerPixel)));
    if (scale >= 1.0)
        return size;
    return QSize(qMax(1, int(size.width() * scale)), qMax(1, int(size.height() * scale)));
}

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

/// The size a TGA, PCX, SGI or Sun raster file gives in its header, before it is read.
QSize sizeInHeader(const QString &path, const QByteArray &format)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QSize();
    const QByteArray head = file.read(32);
    if (head.size() < 32)
        return QSize();
    const auto *bytes = reinterpret_cast<const uchar *>(head.constData());
    if (format == "tga")
        return QSize(qFromLittleEndian<quint16>(bytes + 12), qFromLittleEndian<quint16>(bytes + 14));
    if (format == "pcx")
        return QSize(qFromLittleEndian<quint16>(bytes + 8) - qFromLittleEndian<quint16>(bytes + 4) + 1,
                     qFromLittleEndian<quint16>(bytes + 10) - qFromLittleEndian<quint16>(bytes + 6) + 1);
    if (format == "rgb" || format == "rgba" || format == "sgi" || format == "bw")
        return QSize(qFromBigEndian<quint16>(bytes + 6), qFromBigEndian<quint16>(bytes + 8));
    if (format == "ras")
        return QSize(int(qMin(qFromBigEndian<quint32>(bytes + 4), 0x7fffffffu)), int(qMin(qFromBigEndian<quint32>(bytes + 8), 0x7fffffffu)));
    return QSize();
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
        const Request completed = m_active;
        if (m_stale) {
            m_stale = false;
            // still wanted: read once more
            const auto again = std::find_if(m_visible.cbegin(), m_visible.cend(), [&completed](const Request &request) {
                return covers(completed, request);
            });
            if (again != m_visible.cend() && !m_pending.contains(*again))
                m_pending.prepend(*again);
            startNext();
            return;
        }
        const auto wanted = std::find_if(m_visible.cbegin(), m_visible.cend(), [&completed](const Request &request) {
            return covers(completed, request);
        });
        if (wanted == m_visible.cend()) {
            // The selection moved on and no longer needs this image.
            startNext();
            return;
        }
        const PaneroImageFrame frame = m_watcher.result();
        cacheFrame(completed, frame);
        const bool current = wanted == m_visible.cbegin();
        startNext();
        if (current)
            Q_EMIT frameReady(m_visible.first().path, frame);
        else if (frame.status == PaneroImageFrame::Status::Ready)
            Q_EMIT neighbourReady(completed.path, frame);
    });
}

bool PaneroImageDecoder::supportsPath(const QString &path)
{
    static const QList<QByteArray> formats = QImageReader::supportedImageFormats();
    const QByteArray suffix = QFileInfo(path).suffix().toLower().toLatin1();
    // Qt's list names one or two endings a format; these are the same formats by another name
    static const QHash<QByteArray, QByteArray> others{{"jpe", "jpg"}, {"jfif", "jpg"}, {"dib", "bmp"}, {"apng", "png"}};
    return formats.contains(others.value(suffix, suffix));
}

bool PaneroImageDecoder::Request::operator==(const Request &other) const
{
    return path == other.path && bounds == other.bounds && allowSlowRead == other.allowSlowRead && page == other.page;
}

bool PaneroImageDecoder::covers(const Request &done, const Request &wanted)
{
    // A read allowed on a slow path also answers a request that would only
    // have asked for permission.
    return done.path == wanted.path && done.bounds == wanted.bounds && done.page == wanted.page
        && (done.allowSlowRead || !wanted.allowSlowRead);
}

QSize PaneroImageDecoder::previewSize(const QSize &originalSize, const QSize &bounds)
{
    if (originalSize.isEmpty() || bounds.isEmpty())
        return originalSize;
    const QSize limit = bounds.boundedTo(QSize(MaxPreviewSide, MaxPreviewSide));
    if (originalSize.width() <= limit.width() && originalSize.height() <= limit.height())
        return originalSize;
    const QSize fitted = originalSize.scaled(limit, Qt::KeepAspectRatio);
    return QSize(qMax(1, fitted.width()), qMax(1, fitted.height()));
}

qint64 PaneroImageDecoder::decodeBudget()
{
    return decodeBudgetBytes.loadAcquire();
}

void PaneroImageDecoder::setDecodeBudget(qint64 bytes)
{
    decodeBudgetBytes.storeRelease(bytes > 0 ? bytes : DefaultDecodeBudget);
}

int PaneroImageDecoder::decodeCount()
{
    return decodesStarted.loadAcquire();
}

void PaneroImageDecoder::forget(const QString &path)
{
    dropCached(path);
    if (m_running && m_active.path == path)
        m_stale = true;
}

void PaneroImageDecoder::dropCached(const QString &path)
{
    m_cache.erase(std::remove_if(m_cache.begin(), m_cache.end(), [&path](const CachedFrame &entry) {
        return entry.request.path == path;
    }), m_cache.end());
}

void PaneroImageDecoder::show(const QString &path, const QSize &bounds, const QString &next,
                             const QString &previous, bool allowSlowRead, int page)
{
    m_visible.clear();
    m_visible.append({path, bounds, allowSlowRead, page});
    if (!bounds.isEmpty() && page == 0) {
        for (const QString &neighbour : {next, previous}) {
            // Panero (D-045): the next photo is fetched ahead also from cloud and network
            // folders when the shown one may be read; the previous one only when it is cheap
            const Request request{neighbour, bounds, allowSlowRead && neighbour == next, 0};
            if (!neighbour.isEmpty() && neighbour != path && !m_visible.contains(request))
                m_visible.append(request);
        }
    }

    m_cache.erase(std::remove_if(m_cache.begin(), m_cache.end(), [this](const CachedFrame &entry) {
        return !m_visible.contains(entry.request);
    }), m_cache.end());

    // Cached frames are Ready, so they answer a request whatever its slow-read
    // permission; a decode already running is not queued a second time.
    m_pending.clear();
    for (const Request &request : qAsConst(m_visible)) {
        const bool cached = std::any_of(m_cache.cbegin(), m_cache.cend(), [&request](const CachedFrame &entry) {
            return entry.request.path == request.path && entry.request.bounds == request.bounds && entry.request.page == request.page;
        });
        if (!cached && !(m_running && !m_stale && covers(m_active, request)))
            m_pending.append(request);
    }

    const auto cached = std::find_if(m_cache.cbegin(), m_cache.cend(), [this](const CachedFrame &entry) {
        const Request &wanted = m_visible.first();
        return entry.request.path == wanted.path && entry.request.bounds == wanted.bounds && entry.request.page == wanted.page;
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
    const Request request = m_active;
    m_watcher.setFuture(QtConcurrent::run([request]() {
        return decode(request.path, request.bounds, request.allowSlowRead, request.page, !request.bounds.isEmpty());
    }));
}

void PaneroImageDecoder::cacheFrame(const Request &request, const PaneroImageFrame &frame)
{
    if (frame.status != PaneroImageFrame::Status::Ready)
        return;
    dropCached(request.path);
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

    if (!QFileInfo::exists(path))
        return errorFrame(i18n("“%1” is no longer there.", QFileInfo(path).fileName()), PaneroImageFrame::Status::Gone);

    QImageReader reader(path);
    paneroPrepareReader(reader, path);
    const QByteArray format = reader.format();
    const int pageCount = format == QByteArrayLiteral("tiff") || format == QByteArrayLiteral("tif")
        ? qMax(1, reader.imageCount()) : 1;
    if (page < 0 || page >= pageCount || (page > 0 && !reader.jumpToImage(page)))
        return errorFrame(i18n("This image page could not be read."));
    QSize sourceSize = reader.size();
    QImage whole; // read already, to know its size
    if (sourceSize.isEmpty()) {
        // KDE's readers for TGA, PCX, SGI, RAS, HDR and EPS say the size only with the picture (review 5-2)
        if (format.isEmpty() || !reader.canRead())
            return errorFrame(i18n("The image dimensions could not be read."));
        const QSize told = sizeInHeader(path, format);
        if (QFileInfo(path).size() > MaxUnmeasuredBytes || (told.isValid() && decodedBytes(told, 4) > decodeBudget()))
            return errorFrame(i18n("This image is too large to decode safely."), PaneroImageFrame::Status::TooLarge);
        decodesStarted.fetchAndAddOrdered(1);
        if (!reader.read(&whole))
            return errorFrame(reader.errorString());
        sourceSize = whole.size();
        if (decodedBytes(sourceSize, 4) > decodeBudget())
            return errorFrame(i18n("This image is too large to decode safely."), PaneroImageFrame::Status::TooLarge);
    }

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

    // Size of the decoded image, in the file's own (unrotated) orientation.
    QSize target = sourceSize;
    if (!bounds.isEmpty()) {
        QSize limit = bounds;
        if (swapsAxes)
            limit.transpose();
        target = previewSize(sourceSize, limit);
    }
    // Codecs without reduced-size decoding read every pixel and scale afterwards.
    const int depth = bytesPerPixel(reader);
    const bool scalesWhileDecoding = decodesAtReducedSize(format);
    const qint64 budget = decodeBudget();
    if (decodedBytes(scalesWhileDecoding ? target : sourceSize, depth) > budget) {
        if (!scalesWhileDecoding)
            return errorFrame(i18n("This image is too large to decode safely."), PaneroImageFrame::Status::TooLarge);
        target = fitBudget(target, depth, budget);
    }
    if (!whole.isNull()) {
        frame.image = target == sourceSize ? whole : whole.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        whole = QImage();
    } else {
        if (target != sourceSize)
            reader.setScaledSize(target);
        decodesStarted.fetchAndAddOrdered(1);
        if (!reader.read(&frame.image))
            return errorFrame(reader.errorString());
    }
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
        bool moves = false; // it has more than one picture
        if (reader.supportsAnimation()) {
            moves = reader.imageCount() > 1;
            readAnimation(reader, bounds, frame);
        } else if (format == QByteArrayLiteral("png")) {
            const bool still = frame.canEdit;
            loadPaneroApng(path, bounds, frame);
            moves = still && !frame.canEdit;
        }
        if (!frame.animation.isEmpty())
            frame.canEdit = false;
        else if (moves)
            frame.animationNote = i18n("This animation is too large to play here. You see its first picture.");
    }
    frame.status = PaneroImageFrame::Status::Ready;
    return frame;
}

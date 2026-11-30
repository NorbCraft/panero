/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagemetadata.h"

#include "../FileSystem/panerocloudfiles.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QCache>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMutex>
#include <QtEndian>

#ifdef PANERO_HAVE_EXIV2
#include <exiv2/exiv2.hpp>
#endif

namespace PaneroImageMetadata
{
namespace
{
struct CachedProperties {
    Properties properties;
};
struct CachedCapture {
    CaptureTime capture;
    qint64 size;
    qint64 modifiedSeconds;
};
QCache<QString, CachedProperties> cache(64);
QCache<QString, CachedCapture> captureCache(8192);
QMutex cacheLock;

bool isSlow(const QString &path)
{
    return PaneroSlowPaths::isSlowPath(path) || PaneroCloudFiles::avoidReading(path);
}

#ifdef PANERO_HAVE_EXIV2
quint32 readU32(const QByteArray &profile, int at)
{
    return qFromBigEndian<quint32>(profile.constData() + at);
}

QString profileDescription(const QByteArray &profile)
{
    if (profile.size() < 132)
        return {};
    const quint32 count = readU32(profile, 128);
    if (count > quint32((profile.size() - 132) / 12))
        return {};
    for (quint32 i = 0; i < count; ++i) {
        const int at = 132 + int(i) * 12;
        if (profile.mid(at, 4) != QByteArrayLiteral("desc"))
            continue;
        const quint32 offset = readU32(profile, at + 4);
        const quint32 length = readU32(profile, at + 8);
        if (length < 12 || quint64(offset) + length > quint64(profile.size()))
            return {};
        const int start = int(offset);
        const QByteArray type = profile.mid(start, 4);
        if (type == QByteArrayLiteral("desc")) {
            const quint32 textLength = readU32(profile, start + 8);
            if (textLength > 0 && textLength <= length - 12)
                return QString::fromLatin1(profile.constData() + start + 12, int(textLength - 1)).trimmed();
        }
        if (type == QByteArrayLiteral("mluc") && length >= 28 && readU32(profile, start + 8) > 0
            && readU32(profile, start + 12) >= 12) {
            const quint32 textLength = readU32(profile, start + 20);
            const quint32 textOffset = readU32(profile, start + 24);
            if (!(textLength % 2) && quint64(textOffset) + textLength <= length) {
                QString text;
                text.reserve(int(textLength / 2));
                for (quint32 j = 0; j < textLength; j += 2)
                    text.append(QChar(qFromBigEndian<quint16>(profile.constData() + start + int(textOffset + j))));
                return text.trimmed();
            }
        }
        return {};
    }
    return {};
}

QString tagValue(const Exiv2::ExifData &metadata, const char *key)
{
    const auto tag = metadata.findKey(Exiv2::ExifKey(key));
    return tag == metadata.end() ? QString() : QString::fromStdString(tag->toString()).trimmed();
}

CaptureTime captureTime(const Exiv2::ExifData &exif)
{
    const QString time = tagValue(exif, "Exif.Photo.DateTimeOriginal");
    const QDate date = QDate::fromString(time.left(10), QStringLiteral("yyyy:MM:dd"));
    const QTime clock = QTime::fromString(time.mid(11), QStringLiteral("HH:mm:ss"));
    CaptureTime result;
    if (!date.isValid() || !clock.isValid())
        return result;
    // UTC gives us a sortable wall-clock representation, independent of DST.
    result.clockTime = QDateTime(date, clock, Qt::UTC);
    result.fraction = tagValue(exif, "Exif.Photo.SubSecTimeOriginal");
    for (const QChar ch : qAsConst(result.fraction)) {
        if (ch < QLatin1Char('0') || ch > QLatin1Char('9')) {
            result.fraction.clear();
            break;
        }
    }
    while (result.fraction.endsWith(QLatin1Char('0')))
        result.fraction.chop(1);
    result.offset = tagValue(exif, "Exif.Photo.OffsetTimeOriginal");
    return result;
}

template <typename Data>
QVector<Tag> tags(const Data &data, const Exiv2::ExifData *exif = nullptr)
{
    QVector<Tag> result;
    for (const auto &tag : data) {
        result.append({QString::fromStdString(tag.key()), QString::fromStdString(tag.tagLabel()),
                       QString::fromStdString(tag.print(exif)).left(4096)});
    }
    return result;
}

void readExiv2(const QString &path, Properties &result)
{
    // Exiv2 0.27 requires opt-in to BMFF for HEIF/CR3.
#if !EXIV2_TEST_VERSION(0, 28, 0)
    static const bool bmffEnabled = Exiv2::enableBMFF(true);
    Q_UNUSED(bmffEnabled);
#endif
    try {
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        if (!image.get())
            return;
        image->readMetadata();
        const auto &exif = image->exifData();
        result.capture = captureTime(exif);
        result.exif = tags(exif, &exif);
        result.iptc = tags(image->iptcData());
        result.xmp = tags(image->xmpData());
        if (image->iccProfileDefined()) {
            const auto *data = image->iccProfile();
#if EXIV2_TEST_VERSION(0, 28, 0)
            const QByteArray profile(reinterpret_cast<const char *>(data->c_data()), int(data->size()));
#else
            const QByteArray profile(reinterpret_cast<const char *>(data->pData_), int(data->size_));
#endif
            result.hasProfile = profile.size() >= 128;
            if (result.hasProfile) {
                result.profileName = profileDescription(profile);
                result.profileSpace = QString::fromLatin1(profile.mid(16, 4)).trimmed();
            }
        }
    } catch (const std::exception &) {
        // Qt can display formats whose metadata Exiv2 cannot read.
    }
}
#endif
}

Properties read(const QString &path, bool allowSlowRead)
{
    if (path.isEmpty() || (!allowSlowRead && isSlow(path)))
        return {};
    const QFileInfo file(path);
    if ((!allowSlowRead && isSlow(file.canonicalFilePath())) || !file.isFile())
        return {};
    const QString key = path;
    const QDateTime modified = file.lastModified();
    const qint64 fileSize = file.size();
    {
        QMutexLocker lock(&cacheLock);
        const auto *cached = cache.object(key);
        if (cached && cached->properties.fileSize == fileSize && cached->properties.modified == modified)
            return cached->properties;
    }

    Properties result;
    result.fileSize = fileSize;
    result.modified = modified;
    result.created = file.birthTime();
    QImageReader reader(path);
    result.format = QString::fromLatin1(reader.format()).toUpper();
    result.pixels = reader.size();
    if (reader.transformation() & QImageIOHandler::TransformationRotate90)
        result.pixels.transpose();
#ifdef PANERO_HAVE_EXIV2
    readExiv2(path, result);
#endif
    QMutexLocker lock(&cacheLock);
    cache.insert(key, new CachedProperties{result});
    captureCache.insert(key, new CachedCapture{result.capture, fileSize, modified.toSecsSinceEpoch()});
    return result;
}

CaptureTime captureForListing(const QString &path, qint64 size, qint64 modifiedSeconds)
{
    {
        QMutexLocker lock(&cacheLock);
        const auto *cached = captureCache.object(path);
        if (cached && cached->size == size && cached->modifiedSeconds == modifiedSeconds)
            return cached->capture;
    }
    return read(path).capture;
}

int compareCaptureTime(const CaptureTime &left, const CaptureTime &right)
{
    if (left.clockTime != right.clockTime)
        return left.clockTime < right.clockTime ? -1 : 1;
    return QString::compare(left.fraction, right.fraction, Qt::CaseSensitive);
}
}

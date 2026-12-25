/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagemetadata.h"
#include "paneroeditrecipe.h"
#include "../ToolKit/paneroimagefile.h"

#include "../FileSystem/panerocloudfiles.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QCache>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QSaveFile>
#include <QStringList>
#include <QtEndian>

#include <utility>

#ifdef PANERO_HAVE_EXIV2
#include <exiv2/exiv2.hpp>
#include <exiv2/xmpsidecar.hpp>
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
    int rating;
};
QCache<QString, CachedProperties> cache(64);
QCache<QString, CachedCapture> captureCache(8192);
QMutex cacheLock;

bool isSlow(const QString &path)
{
    return PaneroSlowPaths::isSlowPath(path) || PaneroCloudFiles::avoidReading(path);
}

#ifdef PANERO_HAVE_EXIV2
void initializeExiv2()
{
    static const bool initialized = []() {
        static QMutex xmpLock;
        const bool ok = Exiv2::XmpParser::initialize([](void *data, bool lock) {
            auto *mutex = static_cast<QMutex *>(data);
            if (lock)
                mutex->lock();
            else
                mutex->unlock();
        }, &xmpLock);
#if !EXIV2_TEST_VERSION(0, 28, 0)
        Exiv2::enableBMFF(true);
#endif
        return ok;
    }();
    Q_UNUSED(initialized);
}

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

/// The number in an entry. Exiv2 0.28 gave the function another name.
template<typename Entry>
int numberOf(const Entry &entry)
{
#if EXIV2_TEST_VERSION(0, 28, 0)
    return int(entry.toInt64());
#else
    return int(entry.toLong());
#endif
}

/// Stars 0–5 from XMP Rating, else EXIF Rating; -1 when neither is there.
int ratingOf(const Exiv2::ExifData &exif, const Exiv2::XmpData &xmp)
{
    const auto fromXmp = xmp.findKey(Exiv2::XmpKey("Xmp.xmp.Rating"));
    if (fromXmp != xmp.end())
        return qBound(0, numberOf(*fromXmp), 5); // -1 (rejected) shows as none
    const auto fromExif = exif.findKey(Exiv2::ExifKey("Exif.Image.Rating"));
    if (fromExif != exif.end())
        return qBound(0, numberOf(*fromExif), 5);
    return -1;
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

QByteArray profileOf(Exiv2::Image &image)
{
    if (!image.iccProfileDefined())
        return QByteArray();
#if EXIV2_TEST_VERSION(0, 28, 0)
    const auto &data = image.iccProfile();
    return QByteArray(data.c_str(), int(data.size()));
#else
    const auto *data = image.iccProfile();
    return QByteArray(reinterpret_cast<const char *>(data->pData_), int(data->size_));
#endif
}

void readExiv2(const QString &path, Properties &result)
{
    initializeExiv2();
    try {
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        if (!image.get())
            return;
        image->readMetadata();
        const auto &exif = image->exifData();
        result.capture = captureTime(exif);
        result.rating = qMax(0, ratingOf(exif, image->xmpData()));
        result.exif = tags(exif, &exif);
        result.iptc = tags(image->iptcData());
        result.xmp = tags(image->xmpData());
        if (image->iccProfileDefined()) {
            const QByteArray profile = profileOf(*image);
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
    paneroPrepareReader(reader, path);
    result.format = QString::fromLatin1(reader.format()).toUpper();
    result.pixels = reader.size();
    if (reader.transformation() & QImageIOHandler::TransformationRotate90)
        result.pixels.transpose();
#ifdef PANERO_HAVE_EXIV2
    readExiv2(path, result);
#endif
    if (ratingInSidecar(path)) {
        const int stars = sidecarRating(path + QStringLiteral(".xmp"));
        if (stars >= 0)
            result.rating = stars;
    }
    QMutexLocker lock(&cacheLock);
    cache.insert(key, new CachedProperties{result});
    captureCache.insert(key, new CachedCapture{result.capture, fileSize, modified.toSecsSinceEpoch(), result.rating});
    return result;
}

CaptureTime captureForListing(const QString &path, qint64 size, qint64 modifiedSeconds)
{
    return factsForListing(path, size, modifiedSeconds).capture;
}

ListingFacts factsForListing(const QString &path, qint64 size, qint64 modifiedSeconds)
{
    ListingFacts facts;
    {
        QMutexLocker lock(&cacheLock);
        const auto *cached = captureCache.object(path);
        if (cached && cached->size == size && cached->modifiedSeconds == modifiedSeconds) {
            facts.capture = cached->capture;
            facts.rating = cached->rating;
            return facts;
        }
    }
    const Properties properties = read(path);
    facts.capture = properties.capture;
    facts.rating = properties.rating;
    return facts;
}

void forget(const QString &path)
{
    QMutexLocker lock(&cacheLock);
    cache.remove(path);
    captureCache.remove(path);
}

bool ratingInSidecar(const QString &path)
{
    static const QStringList inside{QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("jpe"), QStringLiteral("jfif"),
                                    QStringLiteral("png"), QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("webp")};
    return !inside.contains(QFileInfo(path).suffix().toLower());
}

int compareCaptureTime(const CaptureTime &left, const CaptureTime &right)
{
    if (left.clockTime != right.clockTime)
        return left.clockTime < right.clockTime ? -1 : 1;
    return QString::compare(left.fraction, right.fraction, Qt::CaseSensitive);
}

#ifdef PANERO_HAVE_EXIV2
namespace
{
/// Says where the photo was taken: the position, and the names photo programs write beside it.
bool isPlace(const std::string &key)
{
    static const char *const starts[] = {
        "Exif.GPSInfo.", "Exif.Image.GPSTag", "Xmp.exif.GPS",
        "Iptc.Application2.City", "Iptc.Application2.SubLocation", "Iptc.Application2.ProvinceState", "Iptc.Application2.CountryCode",
        "Iptc.Application2.CountryName", "Iptc.Application2.LocationCode", "Iptc.Application2.LocationName",
        "Xmp.photoshop.City", "Xmp.photoshop.State", "Xmp.photoshop.Country", "Xmp.iptc.Location", "Xmp.iptc.CountryCode",
        "Xmp.iptcExt.Location", "Xmp.iptcExt.City", "Xmp.iptcExt.Sublocation", "Xmp.iptcExt.ProvinceState", "Xmp.iptcExt.Country",
        "Xmp.iptcExt.WorldRegion", "Xmp.xmpDM.shotLocation",
        // some cameras know the town
        "Exif.Panasonic.Country", "Exif.Panasonic.State", "Exif.Panasonic.City", "Exif.Panasonic.Landmark", "Exif.Panasonic.LocationInfo",
        "Exif.Pentax.City", "Exif.Pentax.HometownCity", "Exif.Pentax.Hometown", "Exif.Pentax.Destination"};
    for (const char *start : starts) {
        if (key.rfind(start, 0) == 0)
            return true;
    }
    return false;
}

/// A small picture of the photo as it was: it would show what was cut away or covered.
bool isStoredPicture(const std::string &key)
{
    return key.rfind("Xmp.xmp.Thumbnails", 0) == 0 || key.find("Preview") != std::string::npos || key.find("Thumbnail") != std::string::npos;
}

template<typename Data> void removeTags(Data &data, bool places)
{
    for (auto item = data.begin(); item != data.end();) {
        const std::string key = item->key();
        if (isStoredPicture(key) || (places && isPlace(key)))
            item = data.erase(item);
        else
            ++item;
    }
}
}
#endif

bool copyForEdit(const QString &original, const QString &output, const QSize &pixels, bool removeLocation)
{
#ifdef PANERO_HAVE_EXIV2
    try {
        initializeExiv2();
        auto source = Exiv2::ImageFactory::open(QFile::encodeName(original).toStdString());
        if (!source.get())
            return true; // Qt-only format with no Exiv2 metadata.
        auto target = Exiv2::ImageFactory::open(QFile::encodeName(output).toStdString());
        if (!target.get())
            return false;
        source->readMetadata();
        target->readMetadata();
        if (!source->exifData().empty() && (target->checkMode(Exiv2::mdExif) & Exiv2::amWrite)) {
            auto exif = target->exifData();
            const QStringList storageTags{
                QStringLiteral("NewSubfileType"), QStringLiteral("SubfileType"), QStringLiteral("BitsPerSample"),
                QStringLiteral("Compression"), QStringLiteral("PhotometricInterpretation"), QStringLiteral("StripOffsets"),
                QStringLiteral("SamplesPerPixel"), QStringLiteral("RowsPerStrip"), QStringLiteral("StripByteCounts"),
                QStringLiteral("PlanarConfiguration"), QStringLiteral("TileWidth"), QStringLiteral("TileLength"),
                QStringLiteral("TileOffsets"), QStringLiteral("TileByteCounts"), QStringLiteral("SubIFDs"),
                QStringLiteral("JPEGInterchangeFormat"), QStringLiteral("JPEGInterchangeFormatLength"), QStringLiteral("ImageWidth"),
                QStringLiteral("ImageLength"), QStringLiteral("SampleFormat"), QStringLiteral("ExtraSamples"),
                QStringLiteral("Predictor"), QStringLiteral("FillOrder"), QStringLiteral("YCbCrSubSampling")
            };
            for (const auto &tag : source->exifData()) {
                const auto group = tag.groupName();
                if (group == "Thumbnail" || group.find("SubImage") == 0 ||
                    (group == "Image" && storageTags.contains(QString::fromStdString(tag.tagName()))))
                    continue;
                if (isStoredPicture(tag.key()) || (removeLocation && isPlace(tag.key())))
                    continue;
                exif[tag.key()].setValue(&tag.value());
            }
            exif["Exif.Image.Orientation"] = uint16_t(1);
            exif["Exif.Photo.PixelXDimension"] = uint32_t(pixels.width());
            exif["Exif.Photo.PixelYDimension"] = uint32_t(pixels.height());
            target->setExifData(exif);
        } else if (!source->exifData().empty()) {
            return false;
        }
        if (!source->iptcData().empty()) {
            if (!(target->checkMode(Exiv2::mdIptc) & Exiv2::amWrite))
                return false;
            auto iptc = source->iptcData();
            removeTags(iptc, removeLocation);
            target->setIptcData(iptc);
        }
        if (!source->xmpData().empty()) {
            if (!(target->checkMode(Exiv2::mdXmp) & Exiv2::amWrite))
                return false;
            auto xmp = source->xmpData();
            removeTags(xmp, removeLocation);
            for (const auto *key : {"Xmp.tiff.Orientation", "Xmp.tiff.ImageWidth", "Xmp.tiff.ImageLength",
                                    "Xmp.exif.PixelXDimension", "Xmp.exif.PixelYDimension"}) {
                auto tag = xmp.findKey(Exiv2::XmpKey(key));
                if (tag != xmp.end()) {
                    const auto name = QString::fromLatin1(key);
                    *tag = name.endsWith(QStringLiteral("Orientation")) ? "1" :
                        QByteArray::number(name.endsWith(QStringLiteral("Width")) || name.endsWith(QStringLiteral("XDimension"))
                                           ? pixels.width() : pixels.height()).toStdString();
                }
            }
            target->setXmpData(xmp);
        }
        target->writeMetadata();
        return true;
    } catch (const std::exception &) {
        return false;
    }
#else
    Q_UNUSED(original);
    Q_UNUSED(output);
    Q_UNUSED(pixels);
    Q_UNUSED(removeLocation);
    return false;
#endif
}

int exifNumber(const QString &path, const char *key, int fallback)
{
#ifdef PANERO_HAVE_EXIV2
    try {
        initializeExiv2();
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        if (!image.get())
            return fallback;
        image->readMetadata();
        const auto &exif = image->exifData();
        const auto tag = exif.findKey(Exiv2::ExifKey(key));
        if (tag == exif.end() || tag->count() < 1)
            return fallback;
        return numberOf(*tag);
    } catch (const std::exception &) {
        return fallback;
    }
#else
    Q_UNUSED(path);
    Q_UNUSED(key);
    return fallback;
#endif
}

int orientation(const QString &path)
{
    const int value = exifNumber(path, "Exif.Image.Orientation", 1);
    return value >= 1 && value <= 8 ? value : 1;
}

bool setOrientation(const QString &path, int orientation, const QSize &pixels)
{
#ifdef PANERO_HAVE_EXIV2
    try {
        initializeExiv2();
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        if (!image.get() || !(image->checkMode(Exiv2::mdExif) & Exiv2::amWrite))
            return false;
        image->readMetadata();
        auto exif = image->exifData();
        exif["Exif.Image.Orientation"] = uint16_t(orientation);
        if (pixels.isValid()) {
            for (const auto *key : {"Exif.Photo.PixelXDimension", "Exif.Photo.PixelYDimension"}) {
                if (exif.findKey(Exiv2::ExifKey(key)) != exif.end())
                    exif[key] = uint32_t(QByteArray(key).endsWith("XDimension") ? pixels.width() : pixels.height());
            }
            Exiv2::ExifThumb(exif).erase();
        }
        image->setExifData(exif);
        auto xmp = image->xmpData();
        if (!xmp.empty() && (image->checkMode(Exiv2::mdXmp) & Exiv2::amWrite)) {
            auto tag = xmp.findKey(Exiv2::XmpKey("Xmp.tiff.Orientation"));
            if (tag != xmp.end())
                *tag = QByteArray::number(orientation).toStdString();
            if (pixels.isValid()) {
                for (const auto *key : {"Xmp.tiff.ImageWidth", "Xmp.tiff.ImageLength", "Xmp.exif.PixelXDimension", "Xmp.exif.PixelYDimension"}) {
                    auto entry = xmp.findKey(Exiv2::XmpKey(key));
                    const QByteArray name(key);
                    if (entry != xmp.end())
                        *entry = QByteArray::number(name.endsWith("Width") || name.endsWith("XDimension") ? pixels.width() : pixels.height()).toStdString();
                }
            }
            image->setXmpData(xmp);
        }
        image->writeMetadata();
        return true;
    } catch (const std::exception &) {
        return false;
    }
#else
    Q_UNUSED(path);
    Q_UNUSED(orientation);
    Q_UNUSED(pixels);
    return false;
#endif
}

QByteArray profile(const QString &path)
{
#ifdef PANERO_HAVE_EXIV2
    try {
        initializeExiv2();
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        if (!image.get())
            return {};
        image->readMetadata();
        return profileOf(*image);
    } catch (const std::exception &) {
        return {};
    }
#else
    Q_UNUSED(path);
    return {};
#endif
}

bool writeProfile(const QString &path, const QByteArray &profile)
{
#ifdef PANERO_HAVE_EXIV2
    try {
        initializeExiv2();
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        if (!image.get())
            return false;
        image->readMetadata();
        Exiv2::DataBuf buffer(reinterpret_cast<const Exiv2::byte *>(profile.constData()), profile.size());
#if EXIV2_TEST_VERSION(0, 28, 0)
        image->setIccProfile(std::move(buffer));
#else
        image->setIccProfile(buffer);
#endif
        image->writeMetadata();
        return true;
    } catch (const std::exception &) {
        return false;
    }
#else
    Q_UNUSED(path);
    Q_UNUSED(profile);
    return false;
#endif
}

#ifdef PANERO_HAVE_EXIV2
namespace
{
const char recipeKey[] = "Xmp.panero.Recipe";

void registerRecipeNamespace()
{
    static const bool registered = []() {
        initializeExiv2();
        Exiv2::XmpProperties::registerNs("https://github.com/NorbCraft/panero/ns/edit/1.0/", "panero");
        return true;
    }();
    Q_UNUSED(registered);
}

bool readXmp(const QString &path, Exiv2::XmpData &data)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 4 * 1024 * 1024)
        return false;
    return Exiv2::XmpParser::decode(data, file.readAll().toStdString()) == 0;
}
}
#endif

QByteArray recipeText(const QString &path)
{
#ifdef PANERO_HAVE_EXIV2
    try {
        registerRecipeNamespace();
        Exiv2::XmpData data;
        if (!QFileInfo::exists(path) || !readXmp(path, data))
            return {};
        const auto item = data.findKey(Exiv2::XmpKey(recipeKey));
        return item == data.end() ? QByteArray() : QByteArray::fromStdString(item->toString());
    } catch (const std::exception &) {
        return {};
    }
#else
    Q_UNUSED(path);
    return {};
#endif
}

QByteArray recipeAsText(const PaneroEditRecipe &recipe)
{
    const auto &tone = recipe.tone;
    const QJsonArray values{6, tone.exposure, tone.contrast, tone.highlights, tone.shadows, tone.whites, tone.blacks,
                           tone.temperature, tone.tint, tone.vibrance, tone.saturation,
                           recipe.turns, recipe.flipHorizontal, recipe.flipVertical, recipe.straighten,
                           recipe.crop.x(), recipe.crop.y(), recipe.crop.width(), recipe.crop.height(),
                           recipe.resizeWidth, recipe.dpi, recipe.sharpen, recipe.noise, recipe.colourNoise,
                           PaneroMarkupOps::toJson(recipe.markup)};
    return QJsonDocument(values).toJson(QJsonDocument::Compact);
}

bool recipeFromText(const QByteArray &text, PaneroEditRecipe &recipe)
{
    const auto values = QJsonDocument::fromJson(text).array();
    const int version = values.at(0).toInt();
    // Version 1 (0.3.0~dev.1) had levels instead of Whites and Blacks.
    // Version 3 (0.3.0~dev.3) has the layout of 2; its crop is in units
    // of the turned photo, where 1 and 2 measured it in the largest level
    // frame of a straightened photo. Such old frames are made to fit when
    // used (PaneroImageOps::cropArea); only test builds wrote them.
    // Version 4 (0.3.0~dev.4) adds Sharpen at the end, version 5
    // (0.3.0~dev.5) Noise Reduction and Colour Noise, version 6
    // (0.9.0~dev) the markup (PH-5) as a JSON text at the end.
    if (!((version == 1 && values.size() == 20) || ((version == 2 || version == 3) && values.size() == 21)
          || (version == 4 && values.size() == 22) || (version == 5 && values.size() == 24) || (version == 6 && values.size() == 25)))
        return false;
    auto number = [&values](int index, int low, int high) {
        return qBound(low, values.at(index).toInt(), high);
    };
    PaneroEditRecipe decoded;
    int next = 1;
    if (version == 1) {
        decoded.tone.exposure = number(1, -40, 40) * 10;
        decoded.tone.contrast = number(2, -100, 100);
        decoded.tone.saturation = number(3, -100, 100);
        decoded.tone.temperature = number(4, -100, 100);
        decoded.tone.tint = number(5, -100, 100);
        decoded.tone.blacks = -qBound(0, number(6, 0, 98) * 5, 100);
        decoded.tone.whites = qBound(0, (100 - number(8, 2, 100)) * 5, 100);
        next = 9;
    } else {
        int *fields[] = {&decoded.tone.exposure, &decoded.tone.contrast, &decoded.tone.highlights, &decoded.tone.shadows,
                         &decoded.tone.whites, &decoded.tone.blacks, &decoded.tone.temperature, &decoded.tone.tint,
                         &decoded.tone.vibrance, &decoded.tone.saturation};
        for (int *field : fields) {
            *field = number(next, field == &decoded.tone.exposure ? -400 : -100, field == &decoded.tone.exposure ? 400 : 100);
            ++next;
        }
    }
    decoded.turns = number(next, 0, 3);
    decoded.flipHorizontal = values.at(next + 1).toBool();
    decoded.flipVertical = values.at(next + 2).toBool();
    decoded.straighten = number(next + 3, -450, 450);
    decoded.crop = QRectF(values.at(next + 4).toDouble(), values.at(next + 5).toDouble(),
                         values.at(next + 6).toDouble(), values.at(next + 7).toDouble());
    // A straightened frame may reach beyond 0…1, never by a whole photo.
    decoded.crop &= QRectF(-1, -1, 3, 3);
    if (decoded.crop.isEmpty())
        return false;
    // Version 1 stored a fixed width and height (the crop had their ratio).
    decoded.resizeWidth = number(next + 8, 0, 32768);
    decoded.dpi = number(version == 1 ? 19 : next + 9, 0, 2400);
    if (version >= 4)
        decoded.sharpen = number(next + 10, 0, 100);
    if (version >= 5) {
        decoded.noise = number(next + 11, 0, 100);
        decoded.colourNoise = number(next + 12, 0, 100);
    }
    if (version >= 6)
        decoded.markup = PaneroMarkupOps::fromJson(values.at(next + 13).toString());
    recipe = decoded;
    return true;
}

bool readRecipe(const QString &path, PaneroEditRecipe &recipe)
{
#ifdef PANERO_HAVE_EXIV2
    try {
        registerRecipeNamespace();
        Exiv2::XmpData data;
        if (!readXmp(path, data))
            return false;
        const auto item = data.findKey(Exiv2::XmpKey(recipeKey));
        if (item == data.end())
            return false;
        return recipeFromText(QByteArray::fromStdString(item->toString()), recipe);
    } catch (const std::exception &) {
        return false;
    }
#else
    Q_UNUSED(path);
    Q_UNUSED(recipe);
    return false;
#endif
}

bool writeRecipe(const QString &path, const PaneroEditRecipe &recipe)
{
#ifdef PANERO_HAVE_EXIV2
    try {
        registerRecipeNamespace();
        Exiv2::XmpData data;
        if (QFileInfo::exists(path) && !readXmp(path, data))
            return false;
        data[recipeKey] = recipeAsText(recipe).toStdString();
        std::string encoded;
        if (Exiv2::XmpParser::encode(encoded, data) != 0)
            return false;
        QSaveFile output(path);
        if (!output.open(QIODevice::WriteOnly) || output.write(encoded.data(), qint64(encoded.size())) != qint64(encoded.size()))
            return false;
        return output.commit();
    } catch (const std::exception &) {
        return false;
    }
#else
    Q_UNUSED(path);
    Q_UNUSED(recipe);
    return false;
#endif
}

namespace
{
/// Windows' percent for 1–5 stars.
int ratingPercent(int stars)
{
    static const int percent[] = {0, 1, 25, 50, 75, 99};
    return percent[qBound(0, stars, 5)];
}
}

bool writeRating(const QString &path, int stars)
{
#ifdef PANERO_HAVE_EXIV2
    stars = qBound(0, stars, 5);
    try {
        initializeExiv2();
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        if (!image.get() || !(image->checkMode(Exiv2::mdXmp) & Exiv2::amWrite))
            return false;
        image->readMetadata();
        auto xmp = image->xmpData();
        const Exiv2::XmpKey rating("Xmp.xmp.Rating");
        const Exiv2::XmpKey microsoft("Xmp.MicrosoftPhoto.Rating");
        auto entry = xmp.findKey(rating);
        if (stars > 0) {
            xmp["Xmp.xmp.Rating"] = QByteArray::number(stars).toStdString();
        } else if (entry != xmp.end()) {
            xmp.erase(entry);
        }
        // the other ratings follow, so no program sees two different ones
        auto percent = xmp.findKey(microsoft);
        if (percent != xmp.end()) {
            if (stars > 0)
                *percent = QByteArray::number(ratingPercent(stars)).toStdString();
            else
                xmp.erase(percent);
        }
        image->setXmpData(xmp);
        if (image->checkMode(Exiv2::mdExif) & Exiv2::amWrite) {
            auto exif = image->exifData();
            bool changed = false;
            for (const char *key : {"Exif.Image.Rating", "Exif.Image.RatingPercent"}) {
                auto tag = exif.findKey(Exiv2::ExifKey(key));
                if (tag == exif.end())
                    continue;
                changed = true;
                if (stars == 0)
                    exif.erase(tag);
                else
                    exif[key] = uint16_t(QByteArray(key).endsWith("Percent") ? ratingPercent(stars) : stars);
            }
            if (changed)
                image->setExifData(exif);
        }
        image->writeMetadata();
        return true;
    } catch (const std::exception &) {
        return false;
    }
#else
    Q_UNUSED(path);
    Q_UNUSED(stars);
    return false;
#endif
}

int sidecarRating(const QString &xmpPath)
{
#ifdef PANERO_HAVE_EXIV2
    if (!QFileInfo(xmpPath).isFile())
        return -1;
    try {
        initializeExiv2();
        Exiv2::XmpData data;
        if (!readXmp(xmpPath, data))
            return -1;
        return ratingOf(Exiv2::ExifData(), data);
    } catch (const std::exception &) {
        return -1;
    }
#else
    Q_UNUSED(xmpPath);
    return -1;
#endif
}

bool writeSidecarRating(const QString &xmpPath, int stars)
{
#ifdef PANERO_HAVE_EXIV2
    stars = qBound(0, stars, 5);
    try {
        registerRecipeNamespace(); // a sidecar may hold Panero's edits too
        Exiv2::XmpData data;
        const bool existed = QFileInfo::exists(xmpPath);
        // never overwrite a sidecar that cannot be read
        if (existed && !readXmp(xmpPath, data))
            return false;
        auto entry = data.findKey(Exiv2::XmpKey("Xmp.xmp.Rating"));
        if (stars > 0)
            data["Xmp.xmp.Rating"] = QByteArray::number(stars).toStdString();
        else if (entry != data.end())
            data.erase(entry);
        if (data.empty())
            return !existed || QFile::remove(xmpPath);
        std::string encoded;
        if (Exiv2::XmpParser::encode(encoded, data) != 0)
            return false;
        QSaveFile output(xmpPath);
        if (!output.open(QIODevice::WriteOnly) || output.write(encoded.data(), qint64(encoded.size())) != qint64(encoded.size()))
            return false;
        return output.commit();
    } catch (const std::exception &) {
        return false;
    }
#else
    Q_UNUSED(xmpPath);
    Q_UNUSED(stars);
    return false;
#endif
}

}

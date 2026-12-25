/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagerotate.h"
#include "panerosafewriter.h"
#include "paneroimagedecoder.h"
#include "paneroimagemetadata.h"
#include "../ToolKit/paneroaccess.h"
#include "../ToolKit/paneroimagefile.h"

#include "../FileSystem/panerocloudfiles.h"
#include "../FileSystem/paneroslowpaths.h"

#include <KLocalizedString>
#include <QColorSpace>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QStorageInfo>
#include <QTemporaryFile>
#include <QTransform>
#include <QtEndian>

#include <cstring>

#ifdef PANERO_HAVE_TURBOJPEG
#include <turbojpeg.h>
#endif

namespace PaneroImageRotate
{
namespace
{
/// An EXIF orientation as "mirror horizontally, then turn clockwise".
struct Orientation {
    bool mirrored;
    int turns;
};

Orientation fromExif(int value)
{
    switch (value) {
    case 2: return {true, 0};
    case 3: return {false, 2};
    case 4: return {true, 2};
    case 5: return {true, 3};
    case 6: return {false, 1};
    case 7: return {true, 1};
    case 8: return {false, 3};
    default: return {false, 0};
    }
}

int toExif(Orientation orientation)
{
    static const int plain[4] = {1, 6, 3, 8};
    static const int mirrored[4] = {2, 7, 4, 5};
    return orientation.mirrored ? mirrored[orientation.turns] : plain[orientation.turns];
}

bool slowPath(const QString &path)
{
    return PaneroSlowPaths::isSlowPath(path) || PaneroCloudFiles::avoidReading(path);
}

QByteArray head(const QString &path, int bytes)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.read(bytes) : QByteArray();
}

/// Lossless WebP stores its picture in a VP8L chunk; animations have ANIM.
bool losslessStillWebp(const QString &path)
{
    const QByteArray data = head(path, 64 * 1024);
    if (!data.startsWith("RIFF") || data.mid(8, 4) != "WEBP")
        return false;
    qint64 at = 12; // the length comes from the file: up to 4 GB, more than an int holds
    while (at + 8 <= data.size()) {
        const QByteArray type = data.mid(int(at), 4);
        const qint64 length = qFromLittleEndian<quint32>(data.constData() + at + 4);
        if (type == "VP8L")
            return true;
        if (type == "VP8 " || type == "ANIM" || type == "ALPH")
            return false;
        at += 8 + length + (length & 1);
    }
    return false;
}

bool progressiveJpeg(const QByteArray &data)
{
    int at = 2;
    while (at + 4 <= data.size()) {
        if (uchar(data.at(at)) != 0xFF)
            return false;
        const uchar marker = uchar(data.at(at + 1));
        if (marker == 0xFF) {
            ++at;
            continue;
        }
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) {
            at += 2;
            continue;
        }
        if (marker == 0xC2 || marker == 0xC6 || marker == 0xCA || marker == 0xCE)
            return true;
        if ((marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC) || marker == 0xDA)
            return false;
        at += 2 + qFromBigEndian<quint16>(data.constData() + at + 2);
    }
    return false;
}

/// Phones write more behind the first picture of a JPEG: the short video of a motion photo, a
/// gain map, a second picture. @p end is where the first picture ends (behind its end marker);
/// @p counted: an MPF segment inside it says how far away the others are, so that nothing
/// between that segment and them may grow or shrink.
struct FirstPicture {
    int end;
    bool counted;
};

FirstPicture firstPicture(const QByteArray &data)
{
    FirstPicture picture{int(data.size()), false};
    qint64 at = 2;
    bool scan = false;
    while (at + 2 <= data.size()) {
        if (scan) { // compressed picture data: only a real marker ends it
            at = data.indexOf('\xFF', int(at));
            if (at < 0 || at + 2 > data.size())
                return picture;
        }
        const uchar marker = uchar(data.at(int(at) + 1));
        if (uchar(data.at(int(at))) != 0xFF)
            return picture; // damaged: leave everything together
        if (marker == 0xFF) {
            ++at;
            continue;
        }
        if (marker == 0xD9) {
            picture.end = int(at + 2);
            return picture;
        }
        if (marker <= 0x01 || (marker >= 0xD0 && marker <= 0xD8)) {
            at += 2;
            continue;
        }
        if (at + 4 > data.size())
            return picture;
        if (marker == 0xE2 && data.mid(int(at + 4), 4) == QByteArray("MPF", 4))
            picture.counted = true;
        scan = marker == 0xDA;
        at += 2 + qFromBigEndian<quint16>(data.constData() + at + 2);
    }
    return picture;
}

#ifdef PANERO_HAVE_TURBOJPEG
TJXOP transformFor(Orientation orientation)
{
    static const TJXOP plain[4] = {TJXOP_NONE, TJXOP_ROT90, TJXOP_ROT180, TJXOP_ROT270};
    static const TJXOP mirrored[4] = {TJXOP_HFLIP, TJXOP_TRANSVERSE, TJXOP_VFLIP, TJXOP_TRANSPOSE};
    return orientation.mirrored ? mirrored[orientation.turns] : plain[orientation.turns];
}

/// The JPEG with its compressed blocks rearranged; empty when the transform
/// would not be perfect (partial blocks at an edge) or the data is unusable.
QByteArray losslessTransform(const QByteArray &jpeg, TJXOP operation, QSize *pixels)
{
    tjhandle handle = tjInitTransform();
    if (!handle)
        return {};
    tjtransform transform;
    std::memset(&transform, 0, sizeof transform);
    transform.op = operation;
    transform.options = TJXOPT_PERFECT | (progressiveJpeg(jpeg) ? TJXOPT_PROGRESSIVE : 0);
    unsigned char *buffer = nullptr;
    unsigned long size = 0;
    QByteArray result;
    if (tjTransform(handle, reinterpret_cast<const unsigned char *>(jpeg.constData()), static_cast<unsigned long>(jpeg.size()), 1,
                    &buffer, &size, &transform, 0) == 0) {
        int width = 0;
        int height = 0;
        int subsampling = 0;
        int colorspace = 0;
        if (tjDecompressHeader3(handle, buffer, size, &width, &height, &subsampling, &colorspace) == 0) {
            result = QByteArray(reinterpret_cast<const char *>(buffer), int(size));
            *pixels = QSize(width, height);
        }
    }
    tjFree(buffer);
    tjDestroy(handle);
    return result;
}
#endif

bool writeAll(QTemporaryFile &file, const QByteArray &data)
{
    return file.write(data) == data.size() && file.flush();
}

QString turnJpeg(const PaneroImageSave::Source &source, int turns, QTemporaryFile &staged, Applied &applied)
{
    QFile input(source.path);
    if (!input.open(QIODevice::ReadOnly))
        return i18n("The photo could not be read: %1", input.errorString());
    const QByteArray data = input.readAll();
    if (data.size() != input.size())
        return i18n("The photo could not be read completely.");
    const int after = turnedOrientation(PaneroImageMetadata::orientation(source.path), turns);
    const FirstPicture first = firstPicture(data);
    const QByteArray behind = data.mid(first.end);
    QByteArray turned;
    QSize pixels;
#ifdef PANERO_HAVE_TURBOJPEG
    const TJXOP operation = transformFor(fromExif(after));
    if (operation != TJXOP_NONE && (behind.isEmpty() || !first.counted))
        turned = losslessTransform(data, operation, &pixels);
#endif
    const bool turnPixels = !turned.isEmpty();
    if (!writeAll(staged, turnPixels ? turned + behind : data))
        return i18n("The rotated photo could not be written: %1", staged.errorString());
    PaneroSafeWriter::release(staged); // (Exiv2 replaces it with its own)
    // Lossless pixels: the photo is now upright as stored. Otherwise only the
    // tag says how to show it (D-036 Q3).
    if (!PaneroImageMetadata::setOrientation(staged.fileName(), turnPixels ? 1 : after, turnPixels ? pixels : QSize()))
        return i18n("The photo's orientation could not be saved in its metadata.");
    if (!behind.isEmpty()) {
        QFile written(staged.fileName());
        if (!written.open(QIODevice::ReadOnly) || !written.seek(qMax<qint64>(0, written.size() - behind.size()))
            || written.readAll() != behind)
            return i18n("The video or second picture stored in this photo could not be kept, so it was not rotated.");
    }
    applied = turnPixels ? Applied::Pixels : Applied::OrientationTag;
    return QString();
}

bool samePixels(QImage left, QImage right)
{
    if (left.size() != right.size())
        return false;
    const auto format = left.depth() > 32 || right.depth() > 32 ? QImage::Format_RGBA64 : QImage::Format_ARGB32;
    return left.convertToFormat(format) == right.convertToFormat(format);
}

QString reencode(const PaneroImageSave::Source &source, const QByteArray &format, int turns, QTemporaryFile &staged, Applied &applied)
{
    QImageReader reader(source.path, format);
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull())
        return i18n("The photo could not be read: %1", reader.errorString());
    // Qt's turned picture forgets the color space it is in
    const QColorSpace space = image.colorSpace();
    const QByteArray profile = PaneroImageMetadata::profile(source.path);
    QImage turned = image.transformed(QTransform().rotate(90 * turns));
    turned.setColorSpace(space);
    image = QImage();
    QImageWriter writer(&staged, format);
    if (format == "tiff")
        writer.setCompression(1); // LZW, lossless
    if (format == "webp")
        writer.setQuality(100); // lossless
    if (!writer.write(turned) || !staged.flush())
        return i18n("The rotated photo could not be written: %1", writer.errorString());
    PaneroSafeWriter::release(staged);
    if (format != "bmp" && !PaneroImageMetadata::copyForEdit(source.path, staged.fileName(), turned.size()))
        return i18n("The photo's metadata could not be kept.");
    auto readBack = [&]() {
        QImageReader check(staged.fileName(), format);
        check.setAutoTransform(true);
        return check.read();
    };
    // The profile itself, byte for byte: Qt knows only the simple ones and writes its own form.
    const QByteArray wanted = profile.isEmpty() && space.isValid() && readBack().colorSpace() != space ? space.iccProfile() : profile;
    if (!wanted.isEmpty() && PaneroImageMetadata::profile(staged.fileName()) != wanted
        && (!PaneroImageMetadata::writeProfile(staged.fileName(), wanted) || PaneroImageMetadata::profile(staged.fileName()) != wanted))
        return i18n("The photo's color profile could not be kept.");
    const QImage written = readBack();
    if (!samePixels(written, turned))
        return i18n("This photo cannot be rotated without changing its pixels. Use Edit to save a rotated copy.");
    applied = Applied::Reencoded;
    return QString();
}

/// The photo as shown, small: enough to see that the turn went the right way.
QImage shownSmall(const QString &path)
{
    QImageReader reader(path);
    paneroPrepareReader(reader, path);
    reader.setAutoTransform(true);
    const QSize stored = reader.size();
    if (stored.width() > 256 || stored.height() > 256)
        reader.setScaledSize(stored.scaled(256, 256, Qt::KeepAspectRatio));
    return reader.read().convertToFormat(QImage::Format_RGB32);
}

/// Read-back check: the written file decodes, and it shows the original
/// turned by @p turns.
bool verify(const QString &original, const QString &staged, int turns)
{
    const QImage after = shownSmall(staged);
    const QImage before = shownSmall(original).transformed(QTransform().rotate(90 * turns));
    if (after.isNull() || after.size() != before.size())
        return false;
    qint64 difference = 0;
    for (int y = 0; y < after.height(); ++y) {
        const auto *left = reinterpret_cast<const QRgb *>(after.constScanLine(y));
        const auto *right = reinterpret_cast<const QRgb *>(before.constScanLine(y));
        for (int x = 0; x < after.width(); ++x) {
            difference += qAbs(qRed(left[x]) - qRed(right[x])) + qAbs(qGreen(left[x]) - qGreen(right[x]))
                + qAbs(qBlue(left[x]) - qBlue(right[x]));
        }
    }
    return difference <= qint64(after.width()) * after.height() * 3 * 4;
}
}

// An animated PNG has an acTL chunk before its image data.
bool animatedPng(const QString &path)
{
    const QByteArray data = head(path, 64 * 1024);
    int at = 8;
    while (at + 8 <= data.size()) {
        const quint32 length = qFromBigEndian<quint32>(data.constData() + at);
        const QByteArray type = data.mid(at + 4, 4);
        if (type == "acTL")
            return true;
        if (type == "IDAT" || length > quint32(data.size()))
            return false;
        at += 12 + int(length);
    }
    return false;
}

int turnedOrientation(int orientation, int quarterTurns)
{
    Orientation turned = fromExif(orientation);
    turned.turns = (((turned.turns + quarterTurns) % 4) + 4) % 4;
    return toExif(turned);
}

Plan plan(const PaneroImageSave::Source &source)
{
    Plan plan;
    if (source.path.isEmpty()) {
        plan.reason = i18n("This photo is rotated in Edit and saved as a copy.");
        return plan;
    }
    if (source.raw) {
        plan.reason = i18n("A RAW photo is never changed: it is rotated in Edit, and the turn is saved with the edit.");
        return plan;
    }
    if (slowPath(source.path)) {
        plan.reason = i18n("Photos in network and cloud folders are rotated in Edit and saved as a copy.");
        return plan;
    }
    const QFileInfo file(source.path);
    const QStorageInfo volume(source.path);
    if (!PaneroAccess::mayWrite(source.path) || !PaneroAccess::mayAdd(file.absolutePath()) || (volume.isValid() && volume.isReadOnly())) {
        plan.reason = i18n("This photo or its folder is read-only, so it is rotated in Edit and saved as a copy.");
        return plan;
    }
    QImageReader reader(source.path);
    paneroPrepareReader(reader, source.path);
    const QByteArray format = reader.format();
    if (format == "jpeg") {
        plan.inPlace = true;
        return plan;
    }
    const bool lossless = format == "png" || format == "bmp" || format == "tiff" || format == "webp";
    if (!lossless || !QImageWriter::supportedImageFormats().contains(format)) {
        const QString name = format.isEmpty() ? file.suffix().toUpper() : QString::fromLatin1(format).toUpper();
        plan.reason = i18n("%1 photos cannot be turned in place without losing quality, so Edit saves a rotated copy.", name);
        return plan;
    }
    if (source.several || reader.imageCount() > 1) {
        plan.reason = i18n("Animations and multi-page images are rotated in Edit and saved as a copy.");
        return plan;
    }
    if (format == "webp" && !losslessStillWebp(source.path)) {
        plan.reason = i18n("This WebP photo is compressed with quality loss, so Edit saves a rotated copy instead of changing it.");
        return plan;
    }
    if (format == "tiff" && PaneroImageMetadata::exifNumber(source.path, "Exif.Image.PhotometricInterpretation", 2) == 5) {
        plan.reason = i18n("CMYK images are rotated in Edit and saved as a copy.");
        return plan;
    }
    // Decoded, turned and read back at full size: three copies in memory.
    const QSize size = reader.size();
    if (!size.isValid() || qint64(size.width()) * size.height() * 8 * 3 > PaneroImageDecoder::decodeBudget()) {
        plan.reason = i18n("This image is too large to rotate in place, so Edit saves a rotated copy.");
        return plan;
    }
    plan.inPlace = true;
    return plan;
}

Result rotate(const PaneroImageSave::Source &source, int quarterTurns)
{
    Result result;
    const int turns = ((quarterTurns % 4) + 4) % 4;
    if (PaneroImageSave::changed(source)) {
        result.sourceChanged = true;
        result.error = i18n("The photo was changed by another program.");
        return result;
    }
    if (turns == 0) {
        result.after = source;
        return result;
    }
    const QByteArray format = QImageReader::imageFormat(source.path);
    auto staged = PaneroImageSave::stage(QFileInfo(source.path).absolutePath());
    if (!staged->open()) {
        result.error = i18n("The rotated photo could not be written: %1", staged->errorString());
        return result;
    }
    result.error = format == "jpeg" ? turnJpeg(source, turns, *staged, result.applied) : reencode(source, format, turns, *staged, result.applied);
    if (!result.error.isEmpty())
        return result;
    if (!verify(source.path, staged->fileName(), turns)) {
        result.error = i18n("The rotated photo failed its read-back check.");
        return result;
    }
    // A turned photo keeps its file date (owner, D-041), so sorting by date
    // does not move it. One second later than before: thumbnail caches and
    // backup tools notice a changed file by its time (D-041).
    if (source.modified.isValid()) {
        QFile dated(staged->fileName());
        if (!dated.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)
            || !dated.setFileTime(source.modified.addSecs(1), QFileDevice::FileModificationTime)) {
            result.error = i18n("The rotated photo could not keep its file date.");
            return result;
        }
    }
    result.error = PaneroImageSave::commit(*staged, source, &result.sourceChanged);
    if (!result.error.isEmpty())
        return result;
    result.after = PaneroImageSave::inspect(source.path, false);
    return result;
}
}

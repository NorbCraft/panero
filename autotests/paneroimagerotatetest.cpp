/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ImageViewer/paneroimagemetadata.h"
#include "../app/ImageViewer/paneroimagerotate.h"
#include "../app/ImageViewer/panerothumbnailcache.h"

#include <QColorSpace>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTransform>
#include <QtEndian>
#include <QtTest>
#include <exiv2/exiv2.hpp>

#include <unistd.h>

class PaneroImageRotateTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // Never the real ~/.cache/thumbnails.
        QStandardPaths::setTestModeEnabled(true);
    }
    void orientationArithmetic();
    void jpegTurnsLosslessly();
    void unalignedJpegChangesOnlyTheTag();
    void jpegKeepsMetadataAndProfile();
    void jpegKeepsWhatFollowsThePicture_data();
    void jpegKeepsWhatFollowsThePicture();
    void pngTurnsExactly();
    void colorProfileIsKept_data();
    void colorProfileIsKept();
    void otherPhotosRotateInEdit();
    void damagedWebpIsRefused();
    void refusesAChangedPhoto();
    void sharedThumbnailFollowsTheFile();

private:
    /// Not symmetric in any direction, so a wrong turn shows.
    static QImage pattern(const QSize &size)
    {
        QImage image(size, QImage::Format_RGB32);
        for (int y = 0; y < size.height(); ++y) {
            for (int x = 0; x < size.width(); ++x) {
                const bool corner = x < size.width() / 4 && y < size.height() / 4;
                image.setPixel(x, y, qRgb(x * 255 / size.width(), y * 255 / size.height(), corner ? 250 : 30));
            }
        }
        return image;
    }
    static QImage shown(const QString &path)
    {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        return reader.read().convertToFormat(QImage::Format_RGB32);
    }
    static QImage stored(const QString &path)
    {
        QImageReader reader(path);
        reader.setAutoTransform(false);
        return reader.read().convertToFormat(QImage::Format_RGB32);
    }
    static int largestDifference(const QImage &left, const QImage &right)
    {
        if (left.size() != right.size())
            return 256;
        int largest = 0;
        for (int y = 0; y < left.height(); ++y) {
            for (int x = 0; x < left.width(); ++x) {
                const QRgb a = left.pixel(x, y);
                const QRgb b = right.pixel(x, y);
                largest = qMax(largest, qMax(qAbs(qRed(a) - qRed(b)), qMax(qAbs(qGreen(a) - qGreen(b)), qAbs(qBlue(a) - qBlue(b)))));
            }
        }
        return largest;
    }
    static QImage turned(const QImage &image, int turns)
    {
        return image.transformed(QTransform().rotate(90 * turns));
    }
    static QByteArray bytes(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    static void setExif(const QString &path, const std::function<void(Exiv2::ExifData &)> &change)
    {
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        image->readMetadata();
        auto exif = image->exifData();
        change(exif);
        image->setExifData(exif);
        image->writeMetadata();
    }
    static QString exifText(const QString &path, const char *key)
    {
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        image->readMetadata();
        const auto tag = image->exifData().findKey(Exiv2::ExifKey(key));
        return tag == image->exifData().end() ? QString() : QString::fromStdString(tag->toString());
    }
};

void PaneroImageRotateTest::orientationArithmetic()
{
    using PaneroImageRotate::turnedOrientation;
    QCOMPARE(turnedOrientation(1, 1), 6);
    QCOMPARE(turnedOrientation(1, -1), 8);
    QCOMPARE(turnedOrientation(6, 1), 3);
    QCOMPARE(turnedOrientation(6, -1), 1);
    QCOMPARE(turnedOrientation(8, 1), 1);
    QCOMPARE(turnedOrientation(3, 2), 1);
    // Mirrored photos keep their mirror and turn.
    QCOMPARE(turnedOrientation(2, 1), 7);
    QCOMPARE(turnedOrientation(5, 1), 2);
    QCOMPARE(turnedOrientation(4, -1), 7);
    QCOMPARE(turnedOrientation(0, 1), 6); // a missing tag counts as 1
}

void PaneroImageRotateTest::jpegTurnsLosslessly()
{
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("photo.jpg"));
    QVERIFY(pattern(QSize(64, 48)).save(path, "JPEG", 92));
    const QDateTime taken(QDate(2023, 5, 6), QTime(7, 8, 9));
    {
        QFile dated(path);
        QVERIFY(dated.open(QIODevice::ReadWrite) && dated.setFileTime(taken, QFileDevice::FileModificationTime));
    }
    const QImage original = stored(path);
    auto source = PaneroImageSave::inspect(path, false);
    QVERIFY2(source.rotateInPlace, qPrintable(source.rotateReason));

    auto result = PaneroImageRotate::rotate(source, 1);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    // The file date stays, one second later (D-041).
    QCOMPARE(QFileInfo(path).lastModified(), taken.addSecs(1));
    QCOMPARE(result.applied, PaneroImageRotate::Applied::Pixels);
    QCOMPARE(QImageReader(path).size(), QSize(48, 64)); // the stored pixels turned
    QCOMPARE(PaneroImageMetadata::orientation(path), 1);
    QVERIFY(largestDifference(shown(path), turned(original, 1)) <= 6);

    // Turning back restores exactly the same pixels: nothing was re-encoded.
    result = PaneroImageRotate::rotate(result.after, -1);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(stored(path), original);
    for (int turn = 0; turn < 4; ++turn) {
        result = PaneroImageRotate::rotate(result.after, 1);
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    }
    QCOMPARE(stored(path), original);
    QCOMPARE(QDir(directory.path()).entryList(QDir::Files | QDir::Hidden), QStringList{QStringLiteral("photo.jpg")});
}

void PaneroImageRotateTest::unalignedJpegChangesOnlyTheTag()
{
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("cropped.jpg"));
    QVERIFY(pattern(QSize(65, 49)).save(path, "JPEG", 92));
    const QImage original = stored(path);
    auto result = PaneroImageRotate::rotate(PaneroImageSave::inspect(path, false), 1);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.applied, PaneroImageRotate::Applied::OrientationTag);
    QCOMPARE(PaneroImageMetadata::orientation(path), 6);
    QCOMPARE(stored(path), original); // the compressed pixels are untouched
    QCOMPARE(shown(path), turned(original, 1));

    result = PaneroImageRotate::rotate(result.after, -1);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(PaneroImageMetadata::orientation(path), 1);
    QCOMPARE(shown(path), original);
}

void PaneroImageRotateTest::jpegKeepsMetadataAndProfile()
{
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("phone.jpg"));
    QImage image = pattern(QSize(64, 48));
    image.setColorSpace(QColorSpace::DisplayP3);
    QVERIFY(image.save(path, "JPEG", 92));
    // Stored sideways with Orientation 6, as phones do.
    setExif(path, [](Exiv2::ExifData &exif) {
        exif["Exif.Image.Orientation"] = uint16_t(6);
        exif["Exif.Photo.DateTimeOriginal"] = std::string("2024:05:06 07:08:09");
        exif["Exif.Photo.PixelXDimension"] = uint32_t(64);
        exif["Exif.Photo.PixelYDimension"] = uint32_t(48);
    });
    const QImage before = shown(path);
    QCOMPARE(before.size(), QSize(48, 64));

    // Shown portrait; one more turn right makes it upside down as stored.
    const auto result = PaneroImageRotate::rotate(PaneroImageSave::inspect(path, false), 1);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.applied, PaneroImageRotate::Applied::Pixels);
    QCOMPARE(PaneroImageMetadata::orientation(path), 1);
    QVERIFY(largestDifference(shown(path), turned(before, 1)) <= 6);
    QCOMPARE(exifText(path, "Exif.Photo.DateTimeOriginal"), QStringLiteral("2024:05:06 07:08:09"));
    QCOMPARE(exifText(path, "Exif.Photo.PixelXDimension"), QStringLiteral("64"));
    QCOMPARE(QImageReader(path).read().colorSpace(), QColorSpace(QColorSpace::DisplayP3));
}

void PaneroImageRotateTest::jpegKeepsWhatFollowsThePicture_data()
{
    QTest::addColumn<bool>("morePictures");
    QTest::newRow("motion photo") << false;
    QTest::newRow("gain map") << true;
}

/// 3-2: phones write a short video or a second picture behind the photo
void PaneroImageRotateTest::jpegKeepsWhatFollowsThePicture()
{
    QFETCH(bool, morePictures);
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("phone.jpg"));
    QVERIFY(pattern(QSize(64, 48)).save(path, "JPEG", 92));
    setExif(path, [](Exiv2::ExifData &exif) { exif["Exif.Image.Orientation"] = uint16_t(6); });
    QByteArray photo = bytes(path);
    QByteArray behind;
    if (morePictures) {
        const QString second = directory.filePath(QStringLiteral("map.jpg"));
        QVERIFY(pattern(QSize(16, 16)).save(second, "JPEG", 92));
        behind = bytes(second);
        QVERIFY(QFile::remove(second));
        // Where the second picture starts is counted from the MPF segment, so that segment and
        // everything behind it have to stay as they are.
        const int tables = photo.indexOf("\xFF\xDB");
        QVERIFY(tables > 0);
        photo.insert(tables, QByteArray("\xFF\xE2\x00\x0E" "MPF\0" "MM\x00\x2A\x00\x00\x00\x08", 16));
    } else {
        behind = QByteArray("\x00\x00\x00\x18" "ftypmp42", 12);
        for (int i = 0; i < 3000; ++i)
            behind.append(char(i * 7));
        behind.append("\xFF\xD9\xFF\xD8", 4); // an end marker inside the video
        behind.append("SEFT");
    }
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(photo + behind) == photo.size() + behind.size());
    }
    const QImage before = shown(path);
    const int mpf = photo.indexOf("MPF");
    auto result = PaneroImageRotate::rotate(PaneroImageSave::inspect(path, false), 1);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QVERIFY(largestDifference(shown(path), turned(before, 1)) <= 6);
    QByteArray after = bytes(path);
    QVERIFY(after.endsWith("\xFF\xD9" + behind));
    QCOMPARE(after.count("SEFT"), behind.count("SEFT"));
    if (morePictures) {
        QCOMPARE(result.applied, PaneroImageRotate::Applied::OrientationTag);
        QCOMPARE(after.mid(after.indexOf("MPF")), (photo + behind).mid(mpf));
    } else {
        QCOMPARE(result.applied, PaneroImageRotate::Applied::Pixels);
    }
    result = PaneroImageRotate::rotate(result.after, -1);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QVERIFY(largestDifference(shown(path), before) <= 6);
    QVERIFY(bytes(path).endsWith("\xFF\xD9" + behind));
}

void PaneroImageRotateTest::colorProfileIsKept_data()
{
    QTest::addColumn<QByteArray>("format");
    for (const QByteArray format : {"png", "tiff", "webp"}) {
        if (QImageWriter::supportedImageFormats().contains(format))
            QTest::newRow(format.constData()) << format;
    }
}

/// 5-8: a picture in a wide color space lost its profile for good
void PaneroImageRotateTest::colorProfileIsKept()
{
    QFETCH(QByteArray, format);
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("wide.") + QString::fromLatin1(format));
    QImage image = pattern(QSize(60, 40));
    image.setColorSpace(QColorSpace::AdobeRgb);
    {
        QImageWriter writer(path, format);
        writer.setQuality(100);
        QVERIFY(writer.write(image));
    } // (closed: Windows replaces no open file)
    if (QImageReader(path).read().colorSpace() != QColorSpace(QColorSpace::AdobeRgb))
        QVERIFY(PaneroImageMetadata::writeProfile(path, QColorSpace(QColorSpace::AdobeRgb).iccProfile()));
    const QByteArray profile = PaneroImageMetadata::profile(path);
    QVERIFY(!profile.isEmpty());
    const auto source = PaneroImageSave::inspect(path, false);
    QVERIFY2(source.rotateInPlace, qPrintable(source.rotateReason));
    const auto result = PaneroImageRotate::rotate(source, 1);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(PaneroImageMetadata::profile(path), profile);
    QCOMPARE(QImageReader(path).read().colorSpace(), QColorSpace(QColorSpace::AdobeRgb));
    QCOMPARE(QImage(path).convertToFormat(QImage::Format_RGB32), turned(pattern(QSize(60, 40)), 1));
}

void PaneroImageRotateTest::pngTurnsExactly()
{
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("deep.png"));
    QImage image(37, 23, QImage::Format_RGBA64);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            image.setPixelColor(x, y, QColor::fromRgba64(quint16(x * 1771), quint16(y * 2851), quint16((x * y) * 97), quint16(65535 - x * 300)));
    }
    QVERIFY(image.save(path, "PNG"));
    const QImage original = QImage(path);
    const auto result = PaneroImageRotate::rotate(PaneroImageSave::inspect(path, false), -1);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.applied, PaneroImageRotate::Applied::Reencoded);
    QCOMPARE(QImage(path).convertToFormat(QImage::Format_RGBA64), turned(original, -1).convertToFormat(QImage::Format_RGBA64));
}

void PaneroImageRotateTest::otherPhotosRotateInEdit()
{
    QTemporaryDir directory;
    const QString raw = directory.filePath(QStringLiteral("camera.cr2"));
    QFile file(raw);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("not really raw");
    file.close();
    auto source = PaneroImageSave::inspect(raw, false);
    QVERIFY(!source.rotateInPlace);
    QVERIFY(!source.rotateReason.isEmpty());

    if (QImageWriter::supportedImageFormats().contains("webp")) {
        const QString lossy = directory.filePath(QStringLiteral("lossy.webp"));
        QVERIFY(pattern(QSize(40, 30)).save(lossy, "WEBP", 80));
        source = PaneroImageSave::inspect(lossy, false);
        QVERIFY(!source.rotateInPlace);
        QVERIFY(source.rotateReason.contains(QStringLiteral("WebP")));
        const QString lossless = directory.filePath(QStringLiteral("lossless.webp"));
        QVERIFY(pattern(QSize(40, 30)).save(lossless, "WEBP", 100));
        source = PaneroImageSave::inspect(lossless, false);
        QVERIFY2(source.rotateInPlace, qPrintable(source.rotateReason));
        const auto result = PaneroImageRotate::rotate(source, 2);
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        QCOMPARE(QImage(lossless).convertToFormat(QImage::Format_RGB32), turned(pattern(QSize(40, 30)), 2));
    }

#ifdef Q_OS_WIN
    {
        // a file marked "Read-only" (a folder cannot be, there)
        const QString photo = directory.filePath(QStringLiteral("read-only.jpg"));
        QVERIFY(pattern(QSize(64, 48)).save(photo, "JPEG"));
        QVERIFY(QFile::setPermissions(photo, QFile::ReadOwner));
        source = PaneroImageSave::inspect(photo, false);
        QFile::setPermissions(photo, QFile::ReadOwner | QFile::WriteOwner);
        QVERIFY(!source.rotateInPlace);
        QVERIFY(source.rotateReason.contains(QStringLiteral("read-only")));
    }
#else
    if (::geteuid() != 0) {
        const QString locked = directory.filePath(QStringLiteral("locked"));
        QVERIFY(QDir().mkpath(locked));
        const QString photo = locked + QStringLiteral("/photo.jpg");
        QVERIFY(pattern(QSize(64, 48)).save(photo, "JPEG"));
        QVERIFY(QFile::setPermissions(locked, QFile::ReadOwner | QFile::ExeOwner));
        source = PaneroImageSave::inspect(photo, false);
        QFile::setPermissions(locked, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QVERIFY(!source.rotateInPlace);
        QVERIFY(source.rotateReason.contains(QStringLiteral("read-only")));
    }
#endif
}

/// 5-1: a chunk length near 4 GB made the position negative (a crash) or left it where it
/// was (for ever)
void PaneroImageRotateTest::damagedWebpIsRefused()
{
    QTemporaryDir directory;
    for (const quint32 length : {0xFFFFFFF8u, 0x80000000u, 0xFFFFFF00u, 0x7FFFFFF6u, 0xFFFFFFFFu, 0x7FFFFFFFu}) {
        QByteArray data = QByteArrayLiteral("RIFF") + QByteArray(4, '\x20') + QByteArrayLiteral("WEBPXXXX");
        char number[4];
        qToLittleEndian(length, number);
        data.append(number, 4);
        data.append(QByteArray(64, 'x'));
        const QString path = directory.filePath(QStringLiteral("%1.webp").arg(length));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(data);
        file.close();
        const auto source = PaneroImageSave::inspect(path, false);
        QVERIFY2(!source.rotateInPlace, qPrintable(path));
    }
}

void PaneroImageRotateTest::refusesAChangedPhoto()
{
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("photo.jpg"));
    QVERIFY(pattern(QSize(64, 48)).save(path, "JPEG"));
    const QByteArray original = bytes(path);
    auto source = PaneroImageSave::inspect(path, false);
    source.size -= 1;
    const auto result = PaneroImageRotate::rotate(source, 1);
    QVERIFY(result.sourceChanged);
    QVERIFY(!result.error.isEmpty());
    QCOMPARE(bytes(path), original);
}

void PaneroImageRotateTest::sharedThumbnailFollowsTheFile()
{
    QTemporaryDir directory;
    const QString path = directory.filePath(QStringLiteral("my photo.jpg"));
    QVERIFY(pattern(QSize(64, 48)).save(path, "JPEG"));
    QVERIFY(PaneroThumbnailCache::load(path).isNull());
    QVERIFY(PaneroThumbnailCache::store(path, pattern(QSize(640, 480))));
    const QImage cached = PaneroThumbnailCache::load(path);
    QCOMPARE(cached.size(), QSize(256, 192));
    // The specification's fields: percent-encoded URI and modification time.
    QVERIFY(QImage(PaneroThumbnailCache::cacheFile(path)).text(QStringLiteral("Thumb::URI")).endsWith(QStringLiteral("/my%20photo.jpg")));
#ifndef Q_OS_WIN // (its rights are those of the folder: the user's profile)
    QCOMPARE(QFile::permissions(PaneroThumbnailCache::cacheFile(path)) & (QFile::ReadOther | QFile::ReadGroup), QFile::Permissions());
#endif
    // A turned photo has a new modification time: the old thumbnail is not used.
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(-60), QFileDevice::FileModificationTime));
    }
    QVERIFY(PaneroThumbnailCache::store(path, pattern(QSize(640, 480))));
    QVERIFY(!PaneroThumbnailCache::load(path).isNull());
    QVERIFY(PaneroImageRotate::rotate(PaneroImageSave::inspect(path, false), 1).error.isEmpty());
    QVERIFY(PaneroThumbnailCache::load(path).isNull());
}

QTEST_GUILESS_MAIN(PaneroImageRotateTest)
#include "paneroimagerotatetest.moc"

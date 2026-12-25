/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ImageViewer/paneroimagemetadata.h"
#include "../app/ImageViewer/paneroimagerating.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QTemporaryDir>
#include <QtTest>
#include <exiv2/exiv2.hpp>

/// Star ratings (PH-7): XMP Rating in the photo or in its sidecar, written
/// safely, read back by the listing and by Photos.
class PaneroImageRatingTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void starText();
    void placeByFormat();
    void jpegHoldsTheRating();
    void linkStaysALink();
    void otherRatingsFollow();
    void pngAndWebp();
    void sidecarForOtherFormats();
    void sidecarKeepsEdits();
    void refusesAChangedPhoto();

private:
    static PaneroImageSave::Source source(const QString &path)
    {
        PaneroImageSave::Source source;
        const QFileInfo file(path);
        source.path = path;
        source.size = file.size();
        source.modified = file.lastModified();
        return source;
    }
    static QImage pattern()
    {
        QImage image(120, 80, QImage::Format_RGB32);
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                image.setPixel(x, y, qRgb(x * 2, y * 3, (x + y) % 256));
        return image;
    }
    static QImage shown(const QString &path)
    {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        return reader.read().convertToFormat(QImage::Format_ARGB32);
    }
    static QString exifValue(const QString &path, const char *key)
    {
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        image->readMetadata();
        const auto &exif = image->exifData();
        const auto found = exif.findKey(Exiv2::ExifKey(key));
        return found == exif.end() ? QString() : QString::fromStdString(found->toString());
    }
    static QString xmpValue(const QString &path, const char *key)
    {
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        image->readMetadata();
        const auto &xmp = image->xmpData();
        const auto found = xmp.findKey(Exiv2::XmpKey(key));
        return found == xmp.end() ? QString() : QString::fromStdString(found->toString());
    }
};

void PaneroImageRatingTest::starText()
{
    QCOMPARE(PaneroImageRating::starText(0), QString());
    QCOMPARE(PaneroImageRating::starText(3), QStringLiteral("★★★☆☆"));
    QCOMPARE(PaneroImageRating::starText(9), QStringLiteral("★★★★★"));
}

void PaneroImageRatingTest::placeByFormat()
{
    for (const char *name : {"a.jpg", "a.JPEG", "a.png", "a.tif", "a.webp"})
        QVERIFY2(!PaneroImageMetadata::ratingInSidecar(QString::fromLatin1(name)), name);
    for (const char *name : {"a.cr2", "a.NEF", "a.dng", "a.heic", "a.avif", "a.gif", "a.bmp"})
        QVERIFY2(PaneroImageMetadata::ratingInSidecar(QString::fromLatin1(name)), name);
}

void PaneroImageRatingTest::jpegHoldsTheRating()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("photo.jpg"));
    QVERIFY(pattern().save(path, "JPEG", 90));
    {
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        image->readMetadata();
        Exiv2::ExifData exif;
        exif["Exif.Photo.DateTimeOriginal"] = "2024:05:06 07:08:09";
        image->setExifData(exif);
        image->writeMetadata();
    }
    const QByteArray pixelsBefore = QByteArray(reinterpret_cast<const char *>(shown(path).constBits()), int(shown(path).sizeInBytes()));
    const auto before = source(path);
    QCOMPARE(PaneroImageMetadata::read(path).rating, 0);

    const auto result = PaneroImageRating::write(before, 4);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(xmpValue(path, "Xmp.xmp.Rating"), QStringLiteral("4"));
    QCOMPARE(PaneroImageMetadata::read(path).rating, 4);
    // the listing sees it, and the date taken is still there
    const QFileInfo now(path);
    const auto facts = PaneroImageMetadata::factsForListing(path, now.size(), now.lastModified().toSecsSinceEpoch());
    QCOMPARE(facts.rating, 4);
    QCOMPARE(facts.capture.clockTime.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")), QStringLiteral("2024-05-06 07:08:09"));
    // the picture is the same; the file date one second later
    const QImage after = shown(path);
    QCOMPARE(QByteArray(reinterpret_cast<const char *>(after.constBits()), int(after.sizeInBytes())), pixelsBefore);
    QCOMPARE(now.lastModified().toSecsSinceEpoch(), before.modified.addSecs(1).toSecsSinceEpoch());
    QCOMPARE(result.after.size, now.size());
    QCOMPARE(result.after.modified, now.lastModified());
    QVERIFY(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size() == 1); // no staged file left

    // 0 removes it
    const auto cleared = PaneroImageRating::write(result.after, 0);
    QVERIFY2(cleared.error.isEmpty(), qPrintable(cleared.error));
    QCOMPARE(xmpValue(path, "Xmp.xmp.Rating"), QString());
    QCOMPARE(PaneroImageMetadata::read(path).rating, 0);
}

/// A photo in a folder of links (an album) is rated itself; the link stays a link (review 3-11).
void PaneroImageRatingTest::linkStaysALink()
{
#ifdef Q_OS_WIN
    QSKIP("Qt's links are shortcut files there");
#endif
    QTemporaryDir dir;
    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("real")) && QDir(dir.path()).mkdir(QStringLiteral("album")));
    const QString real = dir.filePath(QStringLiteral("real/photo.jpg")), link = dir.filePath(QStringLiteral("album/photo.jpg"));
    QVERIFY(pattern().save(real, "JPEG", 90));
    QVERIFY(QFile::link(real, link));
    const auto result = PaneroImageRating::write(source(link), 4);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QVERIFY(QFileInfo(link).isSymLink());
    QCOMPARE(QFileInfo(link).canonicalFilePath(), QFileInfo(real).canonicalFilePath());
    QCOMPARE(PaneroImageMetadata::read(real).rating, 4);
    QCOMPARE(PaneroImageMetadata::read(link).rating, 4);
    // the folder of the photo counts, not the one of the link
    QVERIFY(QFile::setPermissions(dir.filePath(QStringLiteral("real")), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    if (!QFileInfo(dir.filePath(QStringLiteral("real"))).isWritable()) // (not as root)
        QVERIFY(!PaneroImageRating::unavailableReason(link).isEmpty());
    QVERIFY(QFile::setPermissions(dir.filePath(QStringLiteral("real")), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    // a RAW photo's rating lies beside the name that was opened
    QFile raw(dir.filePath(QStringLiteral("real/shot.cr2")));
    QVERIFY(raw.open(QIODevice::WriteOnly) && raw.write("raw") == 3);
    raw.close();
    const QString rawLink = dir.filePath(QStringLiteral("album/shot.cr2"));
    QVERIFY(QFile::link(raw.fileName(), rawLink));
    QVERIFY(PaneroImageRating::write(source(rawLink), 2).error.isEmpty());
    QVERIFY(QFile::exists(rawLink + QStringLiteral(".xmp")));
}

void PaneroImageRatingTest::otherRatingsFollow()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("windows.jpg"));
    QVERIFY(pattern().save(path, "JPEG", 90));
    {
        // as Windows writes them
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        image->readMetadata();
        Exiv2::ExifData exif;
        exif["Exif.Image.Rating"] = uint16_t(2);
        exif["Exif.Image.RatingPercent"] = uint16_t(25);
        image->setExifData(exif);
        image->writeMetadata();
    }
    QCOMPARE(PaneroImageMetadata::read(path).rating, 2); // EXIF only
    const auto result = PaneroImageRating::write(source(path), 5);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(exifValue(path, "Exif.Image.Rating"), QStringLiteral("5"));
    QCOMPARE(exifValue(path, "Exif.Image.RatingPercent"), QStringLiteral("99"));
    QCOMPARE(xmpValue(path, "Xmp.xmp.Rating"), QStringLiteral("5"));
    QVERIFY(PaneroImageRating::write(result.after, 0).error.isEmpty());
    QCOMPARE(exifValue(path, "Exif.Image.Rating"), QString());
    QCOMPARE(PaneroImageMetadata::read(path).rating, 0);
}

void PaneroImageRatingTest::pngAndWebp()
{
    QTemporaryDir dir;
    for (const char *format : {"png", "webp"}) {
        const QString path = dir.filePath(QStringLiteral("photo.%1").arg(QLatin1String(format)));
        QVERIFY(pattern().save(path, format, format == QByteArray("webp") ? 100 : -1));
        const QImage before = shown(path);
        const auto result = PaneroImageRating::write(source(path), 3);
        QVERIFY2(result.error.isEmpty(), qPrintable(QStringLiteral("%1: %2").arg(QLatin1String(format), result.error)));
        QCOMPARE(PaneroImageMetadata::read(path).rating, 3);
        QCOMPARE(shown(path), before);
        QVERIFY(!QFileInfo::exists(path + QStringLiteral(".xmp")));
    }
}

void PaneroImageRatingTest::sidecarForOtherFormats()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("anim.gif"));
    QVERIFY(pattern().save(path, "GIF") || QImage(pattern()).save(path, "BMP"));
    const QByteArray bytes = [&]() { QFile file(path); file.open(QIODevice::ReadOnly); return file.readAll(); }();
    const auto result = PaneroImageRating::write(source(path), 2);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QVERIFY(QFileInfo::exists(path + QStringLiteral(".xmp")));
    QCOMPARE(PaneroImageMetadata::sidecarRating(path + QStringLiteral(".xmp")), 2);
    QCOMPARE(PaneroImageMetadata::read(path).rating, 2);
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), bytes); // the photo itself is untouched
    QVERIFY(PaneroImageRating::write(source(path), 0).error.isEmpty());
    QVERIFY(!QFileInfo::exists(path + QStringLiteral(".xmp"))); // nothing else in it
    QCOMPARE(PaneroImageMetadata::read(path).rating, 0);
}

void PaneroImageRatingTest::sidecarKeepsEdits()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("raw.cr2"));
    QFile raw(path);
    QVERIFY(raw.open(QIODevice::WriteOnly));
    raw.write("not really a raw file");
    raw.close();
    const QString sidecar = path + QStringLiteral(".xmp");
    QFile xmp(sidecar);
    QVERIFY(xmp.open(QIODevice::WriteOnly));
    xmp.write("<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">"
              "<rdf:Description rdf:about=\"\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\" dc:format=\"image/x-canon-cr2\"/>"
              "</rdf:RDF></x:xmpmeta>");
    xmp.close();
    QVERIFY(PaneroImageMetadata::writeSidecarRating(sidecar, 5));
    QCOMPARE(PaneroImageMetadata::sidecarRating(sidecar), 5);
    QVERIFY(PaneroImageMetadata::writeSidecarRating(sidecar, 0));
    QVERIFY(QFileInfo::exists(sidecar)); // dc:format stays
    QCOMPARE(PaneroImageMetadata::sidecarRating(sidecar), -1);
    QVERIFY(xmp.open(QIODevice::ReadOnly));
    QVERIFY(xmp.readAll().contains("image/x-canon-cr2"));
    xmp.close();

    // a sidecar that cannot be read is never replaced
    QVERIFY(xmp.open(QIODevice::WriteOnly));
    xmp.write("<x:xmpmeta broken");
    xmp.close();
    QVERIFY(!PaneroImageMetadata::writeSidecarRating(sidecar, 3));
    QVERIFY(xmp.open(QIODevice::ReadOnly));
    QCOMPARE(xmp.readAll(), QByteArray("<x:xmpmeta broken"));
}

void PaneroImageRatingTest::refusesAChangedPhoto()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("photo.jpg"));
    QVERIFY(pattern().save(path, "JPEG", 90));
    auto stale = source(path);
    stale.size -= 1; // as if another program changed it since
    const auto result = PaneroImageRating::write(stale, 3);
    QVERIFY(result.sourceChanged);
    QVERIFY(!result.error.isEmpty());
    QCOMPARE(PaneroImageMetadata::read(path).rating, 0);
}

QTEST_GUILESS_MAIN(PaneroImageRatingTest)

#include "paneroimageratingtest.moc"

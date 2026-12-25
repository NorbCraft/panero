/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ImageViewer/paneroimagemetadata.h"

#include <exiv2/exiv2.hpp>

#include <QColorSpace>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>

class PaneroImageMetadataTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_runtime.isValid());
        qputenv("XDG_RUNTIME_DIR", QFile::encodeName(m_runtime.path()));
    }

    void readProperties()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("camera.jpg"));
        QVERIFY(createPhoto(path));

        const auto info = PaneroImageMetadata::read(path);
        QCOMPARE(info.format, QStringLiteral("JPEG"));
        QCOMPARE(info.pixels, QSize(20, 32));
        QCOMPARE(info.capture.clockTime, QDateTime(QDate(2025, 6, 12), QTime(13, 14, 15), Qt::UTC));
        QCOMPARE(info.capture.fraction, QStringLiteral("125"));
        QCOMPARE(info.capture.offset, QStringLiteral("+02:00"));
        QCOMPARE(info.iptc.first().value, QStringLiteral("Panero test caption"));
        QVERIFY(!info.xmp.isEmpty());
        QVERIFY(info.hasProfile);
        QCOMPARE(info.profileSpace, QStringLiteral("RGB"));
    }

    /// Exiv2 gets the name as bytes: on Windows in the program's code page (UTF-8 by its manifest)
    void namesOfEveryLanguage()
    {
        QTemporaryDir directory;
        const QString path = directory.filePath(QString::fromUtf8("Ωμέγα фото 写真 ő.jpg"));
        QVERIFY(createPhoto(path));
        const auto info = PaneroImageMetadata::read(path);
        QCOMPARE(info.capture.clockTime, QDateTime(QDate(2025, 6, 12), QTime(13, 14, 15), Qt::UTC));
        QVERIFY(info.hasProfile);
    }

    void fractionsOrderCameraClock()
    {
        PaneroImageMetadata::CaptureTime first;
        first.clockTime = QDateTime(QDate(2025, 1, 1), QTime(12, 0), Qt::UTC);
        first.fraction = QStringLiteral("005");
        first.offset = QStringLiteral("-06:00");
        auto second = first;
        second.fraction = QStringLiteral("01");
        second.offset = QStringLiteral("+12:00");
        QVERIFY(PaneroImageMetadata::compareCaptureTime(first, second) < 0);
        second.fraction = first.fraction;
        QCOMPARE(PaneroImageMetadata::compareCaptureTime(first, second), 0);
    }

#ifndef Q_OS_WIN
    void remotePropertiesRequirePermission()
    {
        QVERIFY(QDir().mkpath(m_runtime.filePath(QStringLiteral("panero-cloud/fixture"))));
        const QString path = m_runtime.filePath(QStringLiteral("panero-cloud/fixture/camera.jpg"));
        QVERIFY(createPhoto(path));
        QVERIFY(!PaneroImageMetadata::read(path).capture.isValid());
        const QFileInfo file(path);
        const qint64 modified = file.lastModified().toSecsSinceEpoch();
        QVERIFY(!PaneroImageMetadata::captureForListing(path, file.size(), modified).isValid());
        QVERIFY(PaneroImageMetadata::read(path, true).capture.isValid());
        QVERIFY(PaneroImageMetadata::captureForListing(path, file.size(), modified).isValid());
    }
#endif

private:
    QTemporaryDir m_runtime;

    static bool createPhoto(const QString &path)
    {
        QImage photo(32, 20, QImage::Format_RGB32);
        photo.fill(Qt::cyan);
        photo.setColorSpace(QColorSpace::SRgb);
        if (!photo.save(path))
            return false;
        auto image = Exiv2::ImageFactory::open(QFile::encodeName(path).toStdString());
        image->readMetadata();
        image->exifData()["Exif.Image.Orientation"] = uint16_t(6);
        image->exifData()["Exif.Image.Make"] = "Panero Test Camera";
        image->exifData()["Exif.Photo.DateTimeOriginal"] = "2025:06:12 13:14:15";
        image->exifData()["Exif.Photo.SubSecTimeOriginal"] = "1250";
        image->exifData()["Exif.Photo.OffsetTimeOriginal"] = "+02:00";
        image->iptcData()["Iptc.Application2.Caption"] = "Panero test caption";
        image->xmpData()["Xmp.dc.description"] = "Panero test description";
        image->writeMetadata();
        return true;
    }
};

QTEST_GUILESS_MAIN(PaneroImageMetadataTest)
#include "paneroimagemetadatatest.moc"

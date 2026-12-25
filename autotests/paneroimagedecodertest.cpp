/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ImageViewer/harness/fixtures.h"
#include "../app/ImageViewer/paneroimagedecoder.h"

#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>
#include <QThreadPool>

class PaneroImageDecoderTest : public QObject
{
    Q_OBJECT

private:
    /// A GIF of 16 x 16 pixels; its data is not compressed (a clear code every 100 pixels).
    static QByteArray gif(int pictures)
    {
        QByteArray data("GIF89a");
        data += QByteArray::fromHex("10001000f60000"); // 16 x 16, 128 colours
        for (int i = 0; i < 128; ++i)
            data += QByteArray(3, char(i * 2));
        for (int picture = 0; picture < pictures; ++picture) {
            if (pictures > 1)
                data += QByteArray::fromHex("21f904040a000000"); // 0.1 s
            data += QByteArray::fromHex("2c0000000010001000") + QByteArray(1, 0) + QByteArray(1, 7);
            QByteArray codes;
            for (int pixel = 0; pixel < 256; ++pixel) {
                if (pixel % 100 == 0)
                    codes += char(128);
                codes += char((pixel + picture) % 128);
            }
            codes += char(129);
            for (int at = 0; at < codes.size(); at += 255)
                data += char(qMin(255, codes.size() - at)) + codes.mid(at, 255);
            data += QByteArray(1, 0);
        }
        return data + ';';
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        qputenv("XDG_RUNTIME_DIR", QFile::encodeName(m_dir.path()));
    }

    void orientation_data()
    {
        QTest::addColumn<int>("orientation");
        QTest::addColumn<QColor>("topLeft");
        const QColor corners[]{Qt::red, Qt::green, Qt::yellow, Qt::blue, Qt::red, Qt::blue, Qt::yellow, Qt::green};
        for (int i = 0; i < 8; ++i)
            QTest::newRow(qPrintable(QString::number(i + 1))) << i + 1 << corners[i];
    }

    void orientation()
    {
        QFETCH(int, orientation);
        QFETCH(QColor, topLeft);
        QImage image(120, 80, QImage::Format_RGB32);
        {
            QPainter painter(&image);
            painter.fillRect(0, 0, 60, 40, Qt::red);
            painter.fillRect(60, 0, 60, 40, Qt::green);
            painter.fillRect(0, 40, 60, 40, Qt::blue);
            painter.fillRect(60, 40, 60, 40, Qt::yellow);
        }
        QFile file(m_dir.filePath(QStringLiteral("orientation.jpg")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray jpeg = orientedJpeg(image, orientation);
        QVERIFY(!jpeg.isEmpty());
        QCOMPARE(file.write(jpeg), qint64(jpeg.size()));
        file.close();

        const auto frame = PaneroImageDecoder::decode(file.fileName(), QSize(48, 48));
        QCOMPARE(frame.status, PaneroImageFrame::Status::Ready);
        QCOMPARE(frame.originalSize, orientation >= 5 ? QSize(80, 120) : QSize(120, 80));
        QCOMPARE(frame.image.size(), orientation >= 5 ? QSize(32, 48) : QSize(48, 32));
        const QColor corner = frame.image.pixelColor(3, 3);
        QVERIFY(qAbs(corner.red() - topLeft.red()) <= 20);
        QVERIFY(qAbs(corner.green() - topLeft.green()) <= 20);
        QVERIFY(qAbs(corner.blue() - topLeft.blue()) <= 20);
    }

    void oversizedImage()
    {
        // The PNG advertises 20,000 by 20,000 pixels without allocating a bitmap.
        const QByteArray header = QByteArray::fromHex(
            "89504e470d0a1a0a0000000d4948445200004e2000004e2008020000006c12d16e"
            "000000004944415435af061e0000000049454e44ae426082");
        QFile file(m_dir.filePath(QStringLiteral("huge.png")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(header), qint64(header.size()));
        file.close();
        const auto frame = PaneroImageDecoder::decode(file.fileName(), QSize(100, 100));
        QCOMPARE(frame.status, PaneroImageFrame::Status::TooLarge);
    }

    void cameraSizedPhotoOpens()
    {
        // 45 megapixels (Nikon Z8, Canon R5 class); refused before the memory budget (C1).
        QImage image(8256, 5504, QImage::Format_Grayscale8);
        image.fill(128);
        const QString path = m_dir.filePath(QStringLiteral("camera45.jpg"));
        QVERIFY(image.save(path, "JPEG", 80));
        image = QImage();
        const auto preview = PaneroImageDecoder::decode(path, QSize(3840, 1600));
        QCOMPARE(preview.status, PaneroImageFrame::Status::Ready);
        QCOMPARE(preview.originalSize, QSize(8256, 5504));
        QCOMPARE(preview.image.size(), QSize(2400, 1600));
    }

    void decodeBudget()
    {
        QImage image(2000, 1000, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        const QString jpeg = m_dir.filePath(QStringLiteral("budget.jpg"));
        const QString png = m_dir.filePath(QStringLiteral("budget.png"));
        QVERIFY(image.save(jpeg, "JPEG", 90));
        QVERIFY(image.save(png, "PNG"));

        // 2000 x 1000 x 4 bytes = 8 MB; allow 2 MB.
        PaneroImageDecoder::setDecodeBudget(2 * 1024 * 1024);
        const auto full = PaneroImageDecoder::decode(jpeg, QSize());
        QCOMPARE(full.status, PaneroImageFrame::Status::Ready);
        QCOMPARE(full.originalSize, QSize(2000, 1000));
        QVERIFY(qint64(full.image.width()) * full.image.height() * 4 <= 2 * 1024 * 1024);
        QVERIFY(full.image.width() >= 900);
        QCOMPARE(PaneroImageDecoder::decode(jpeg, QSize(400, 400)).image.size(), QSize(400, 200));
        // PNG cannot decode at a reduced size: every pixel would be read.
        QCOMPARE(PaneroImageDecoder::decode(png, QSize(400, 400)).status, PaneroImageFrame::Status::TooLarge);
        PaneroImageDecoder::setDecodeBudget(0);
        QCOMPARE(PaneroImageDecoder::decode(png, QSize(400, 400)).status, PaneroImageFrame::Status::Ready);
    }

    void previewSize()
    {
        QCOMPARE(PaneroImageDecoder::previewSize(QSize(6000, 4000), QSize(3840, 1600)), QSize(2400, 1600));
        QCOMPARE(PaneroImageDecoder::previewSize(QSize(16000, 4000), QSize(20000, 20000)), QSize(4096, 1024));
        QCOMPARE(PaneroImageDecoder::previewSize(QSize(800, 600), QSize(3840, 1600)), QSize(800, 600));
        QCOMPARE(PaneroImageDecoder::previewSize(QSize(800, 600), QSize()), QSize(800, 600));
    }

    void prefetchIsReused()
    {
        // Moving to the neighbour whose prefetch is running must not decode it again (H5).
        QStringList paths;
        for (int i = 0; i < 3; ++i) {
            const QString path = m_dir.filePath(QStringLiteral("browse%1.png").arg(i));
            QVERIFY(writeImage(path));
            paths << path;
        }
        PaneroImageDecoder decoder;
        QStringList shown;
        connect(&decoder, &PaneroImageDecoder::frameReady, this, [&](const QString &path, const PaneroImageFrame &frame) {
            QCOMPARE(frame.status, PaneroImageFrame::Status::Ready);
            shown << path;
            // Like a user pressing the arrow key the moment a photo appears.
            if (path == paths.at(0))
                decoder.show(paths.at(1), QSize(64, 64), paths.at(2), paths.at(0));
        });
        const int start = PaneroImageDecoder::decodeCount();
        decoder.show(paths.at(0), QSize(64, 64), paths.at(1));
        QTRY_COMPARE(shown, (QStringList{paths.at(0), paths.at(1)}));
        QTRY_COMPARE(PaneroImageDecoder::decodeCount() - start, 3);
        QTest::qWait(100);
        QCOMPARE(PaneroImageDecoder::decodeCount() - start, 3);
        QCOMPARE(shown.size(), 2);
    }

    void animatedPng()
    {
        // Three synthetic frames: red canvas, blue corner disposed to the
        // previous canvas, then green at the top left.
        const auto data = QByteArray::fromBase64(
            "iVBORw0KGgoAAAANSUhEUgAAAAQAAAAECAYAAACp8Z5+AAAACGFjVEwAAAADAAAAAiDj2+wAAAAaZmNUTAAA"
            "AAAAAAAEAAAABAAAAAAAAAAAAAEAGQAASRIeyAAAABJJREFUeJxj+M/A8B8ZM5AuAAA8QB/h4IF3tAAAABpm"
            "Y1RMAAAAAQAAAAIAAAACAAAAAgAAAAIAAQAZAgCQguGXAAAAFGZkQVQAAAACeJxjYGD4/x+CoQwAP9IH+dYA"
            "wU0AAAAaZmNUTAAAAAMAAAABAAAAAQAAAAAAAAAAAAEAGQABRf0kUgAAABFmZEFUAAAABHicY2D4z/AfAAQBA"
            "f+aJaIqAAAAAElFTkSuQmCC");
        QFile file(m_dir.filePath(QStringLiteral("animation.apng")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data), qint64(data.size()));
        file.close();
        const auto frame = PaneroImageDecoder::decode(file.fileName(), QSize(20, 20), false, 0, true);
        QCOMPARE(frame.status, PaneroImageFrame::Status::Ready);
        QCOMPARE(frame.animation.size(), 3);
        QCOMPARE(frame.loops, 1);
        QCOMPARE(frame.animation.at(0).first.pixelColor(3, 3), QColor(Qt::red));
        QCOMPARE(frame.animation.at(1).first.pixelColor(3, 3), QColor(Qt::blue));
        QCOMPARE(frame.animation.at(2).first.pixelColor(3, 3), QColor(Qt::red));
        QCOMPARE(frame.animation.at(2).first.pixelColor(0, 0), QColor(Qt::green));
    }

    void animatedWebP()
    {
        if (!PaneroImageDecoder::supportsPath(QStringLiteral("file.webp")))
            QSKIP("The Qt WebP plugin is unavailable.");
        const auto data = QByteArray::fromBase64(
            "UklGRsAAAABXRUJQVlA4WAoAAAACAAAACwAABwAAQU5JTQYAAAD/////AABBTk1GSAAAAAAAAAAAAAsAAAcAAPoAAAJ"
            "WUDggMAAAANABAJ0BKgwACAACADQloAJ0ugH4AAOwAP7wxAv/ILlhdcjX/yA/5Af8gP/48gAAAEFOTUZEAAAAAAAA"
            "AAAACwAABwAA+gAAAFZQOCAsAAAAlAEAnQEqDAAIAAAANCWgAnS6AAOYAP75k2//kB//kB//kB//ID/iF3sgMAA=");
        QFile file(m_dir.filePath(QStringLiteral("animation.webp")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data), qint64(data.size()));
        file.close();
        const auto frame = PaneroImageDecoder::decode(file.fileName(), QSize(20, 20), false, 0, true);
        QCOMPARE(frame.status, PaneroImageFrame::Status::Ready);
        QCOMPARE(frame.animation.size(), 2);
        QVERIFY(frame.animation.at(0).first.pixelColor(5, 5).red() > 200);
        QVERIFY(frame.animation.at(1).first.pixelColor(5, 5).blue() > 200);
    }

    /// KDE's readers for these types say the size only with the picture (review 5-2).
    void sizeOnlyKnownAfterReading_data()
    {
        QTest::addColumn<QString>("suffix");
        QTest::addColumn<QByteArray>("data"); // empty: written by the plugin itself
        for (const char *suffix : {"tga", "pcx", "rgb", "rgba", "sgi", "eps"})
            QTest::newRow(suffix) << QString::fromLatin1(suffix) << QByteArray();
        QByteArray ras = QByteArray::fromHex("59a66a95000000280000001e0000001800000e10000000010000000000000000");
        ras += QByteArray(40 * 30 * 3, char(0x40));
        QTest::newRow("ras") << QStringLiteral("ras") << ras;
        QByteArray hdr("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 30 +X 40\n");
        for (int i = 0; i < 40 * 30; ++i)
            hdr += QByteArray::fromHex("80402080");
        QTest::newRow("hdr") << QStringLiteral("hdr") << hdr;
    }

    void sizeOnlyKnownAfterReading()
    {
        QFETCH(QString, suffix);
        QFETCH(QByteArray, data);
        const QString path = m_dir.filePath(QStringLiteral("unmeasured.") + suffix);
        if (!PaneroImageDecoder::supportsPath(path))
            QSKIP("no plugin for this type");
        if (data.isEmpty()) {
            QImage image(40, 30, QImage::Format_RGB32);
            image.fill(QColor(200, 40, 40));
            QImageWriter writer(path, suffix == QLatin1String("sgi") || suffix == QLatin1String("rgba") ? QByteArrayLiteral("rgb") : suffix.toLatin1());
            if (!writer.write(image))
                QSKIP("the plugin does not write this type");
        } else {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(data), qint64(data.size()));
        }
        const auto whole = PaneroImageDecoder::decode(path, QSize());
        if (suffix == QLatin1String("eps") && whole.status != PaneroImageFrame::Status::Ready)
            QSKIP("EPS needs Ghostscript");
        QVERIFY2(whole.status == PaneroImageFrame::Status::Ready, qPrintable(whole.error));
        QCOMPARE(whole.image.size(), whole.originalSize);
        if (suffix != QLatin1String("eps"))
            QCOMPARE(whole.originalSize, QSize(40, 30));
        const auto small = PaneroImageDecoder::decode(path, QSize(20, 20));
        QCOMPARE(small.status, PaneroImageFrame::Status::Ready);
        QCOMPARE(small.originalSize, whole.originalSize);
        QVERIFY(small.image.width() <= 20 && small.image.height() <= 20 && !small.image.isNull());
        QVERIFY(small.canEdit);
    }

    /// ... and a header that promises a giant picture is refused before it is read.
    void giantInTheHeader()
    {
        if (!PaneroImageDecoder::supportsPath(QStringLiteral("a.tga")))
            QSKIP("no TGA plugin");
        QByteArray tga = QByteArray::fromHex("00000a000000000000000000ffffffff2020");
        tga += QByteArray(200, char(0xff));
        QFile file(m_dir.filePath(QStringLiteral("giant.tga")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(tga), qint64(tga.size()));
        file.close();
        const int before = PaneroImageDecoder::decodeCount();
        const auto status = PaneroImageDecoder::decode(file.fileName(), QSize(100, 100)).status;
        // Qt's own TGA plugin does not know such a header, the one of KImageFormats does
        if (QImageReader(file.fileName()).canRead())
            QCOMPARE(status, PaneroImageFrame::Status::TooLarge);
        else
            QVERIFY(status != PaneroImageFrame::Status::Ready);
        QCOMPARE(PaneroImageDecoder::decodeCount(), before);
    }

    /// An animation that is too large to be kept says so (review 5-9).
    void largeAnimationSaysSo_data()
    {
        QTest::addColumn<int>("pictures");
        QTest::addColumn<bool>("plays");
        QTest::newRow("a still picture") << 1 << false;
        QTest::newRow("a short one") << 5 << true;
        QTest::newRow("a long one") << 300 << false;
    }

    void largeAnimationSaysSo()
    {
        QFETCH(int, pictures);
        QFETCH(bool, plays);
        const QString path = m_dir.filePath(QStringLiteral("moving%1.gif").arg(pictures));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(gif(pictures));
        file.close();
        const auto frame = PaneroImageDecoder::decode(path, QSize(200, 200), false, 0, true);
        QCOMPARE(frame.status, PaneroImageFrame::Status::Ready);
        QCOMPARE(frame.image.size(), QSize(16, 16));
        QCOMPARE(!frame.animation.isEmpty(), plays);
        QCOMPARE(!frame.animationNote.isEmpty(), pictures > 1 && !plays);
        QCOMPARE(frame.canEdit, pictures == 1);
    }

    /// A photo that was deleted has an answer of its own (review 5-13).
    void saysThatThePhotoIsGone()
    {
        const auto frame = PaneroImageDecoder::decode(m_dir.filePath(QStringLiteral("deleted.jpg")), QSize(100, 100));
        QCOMPARE(frame.status, PaneroImageFrame::Status::Gone);
        QVERIFY(frame.error.contains(QStringLiteral("deleted.jpg")));
    }

    /// What was read before the file was changed is not shown any more (review 5-12).
    void changedWhileItIsRead()
    {
        const QString path = m_dir.filePath(QStringLiteral("turned.png"));
        QImage image(60, 30, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(path));
        PaneroImageDecoder decoder;
        QVector<QSize> shown;
        connect(&decoder, &PaneroImageDecoder::frameReady, this, [&shown](const QString &, const PaneroImageFrame &frame) { shown << frame.originalSize; });
        decoder.show(path, QSize());
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000)); // read, and not yet told
        QVERIFY(image.transformed(QTransform().rotate(90)).save(path));
        decoder.forget(path);
        QTRY_VERIFY(!shown.isEmpty());
        QTest::qWait(100);
        QCOMPARE(shown, QVector<QSize>{QSize(30, 60)});
        // asked for again while the old one is still being read
        shown.clear();
        decoder.show(path, QSize(500, 500));
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        QVERIFY(image.save(path));
        decoder.forget(path);
        decoder.show(path, QSize(500, 500));
        QTRY_VERIFY(!shown.isEmpty());
        QTest::qWait(100);
        QCOMPARE(shown, QVector<QSize>{QSize(60, 30)});
    }

#ifndef Q_OS_WIN
    void cloudRequiresExplicitRead()
    {
        const QString mount = m_dir.filePath(QStringLiteral("panero-cloud/mock"));
        QVERIFY(QDir().mkpath(mount));
        const QString path = mount + QStringLiteral("/fixture.png");
        QVERIFY(writeImage(path));
        QCOMPARE(PaneroImageDecoder::decode(path, QSize(100, 100)).status, PaneroImageFrame::Status::NeedsExplicitLoad);

        const QString link = m_dir.filePath(QStringLiteral("link.png"));
        QVERIFY(QFile::link(path, link));
        QCOMPARE(PaneroImageDecoder::decode(link, QSize(100, 100)).status, PaneroImageFrame::Status::NeedsExplicitLoad);
        QCOMPARE(PaneroImageDecoder::decode(path, QSize(100, 100), true).status, PaneroImageFrame::Status::Ready);
    }
#endif

    void staleSelections()
    {
        QStringList paths;
        for (int i = 0; i < 5; ++i) {
            const QString path = m_dir.filePath(QStringLiteral("queue%1.png").arg(i));
            QVERIFY(writeImage(path));
            paths << path;
        }

        PaneroImageDecoder decoder;
        QStringList results;
        connect(&decoder, &PaneroImageDecoder::frameReady, this, [&results](const QString &path, const PaneroImageFrame &frame) {
            if (frame.status == PaneroImageFrame::Status::Ready)
                results << path;
        });
        for (int i = 0; i < 200; ++i) {
            const int index = i % paths.size();
            decoder.show(paths.at(index), QSize(64, 64), paths.value(index + 1), paths.value(index - 1));
        }
        QTRY_COMPARE(results, QStringList{paths.last()});
        QTest::qWait(50);
        QCOMPARE(results, QStringList{paths.last()});
    }

private:
    static bool writeImage(const QString &path)
    {
        QImage image(160, 100, QImage::Format_RGB32);
        image.fill(Qt::blue);
        return image.save(path);
    }

    QTemporaryDir m_dir;
};

QTEST_GUILESS_MAIN(PaneroImageDecoderTest)
#include "paneroimagedecodertest.moc"

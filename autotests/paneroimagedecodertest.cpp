/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ImageViewer/harness/fixtures.h"
#include "../app/ImageViewer/paneroimagedecoder.h"

#include <QDir>
#include <QFile>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>

class PaneroImageDecoderTest : public QObject
{
    Q_OBJECT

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

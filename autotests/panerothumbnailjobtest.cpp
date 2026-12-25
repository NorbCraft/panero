/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The Thumbnails view's pictures where KDE's thumbnail programs do not exist (Windows).

#include "../app/ImageViewer/panerothumbnailcache.h"
#include "../app/ImageViewer/panerothumbnailjob.h"
#include "../app/Tools/paneromediaview.h"
#include "../app/Tools/paneropagerenderer.h"

#include <QImageReader>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <atomic>

namespace
{
QImage plain(const QSize &size, const QColor &colour)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(colour);
    return image;
}

class Media : public PaneroMediaProvider
{
public:
    PaneroMediaView *createView(QWidget *) const override { return nullptr; }
    Probe probe(const QString &path, int frameSide) const override
    {
        ++asked;
        Probe probe;
        if (!path.contains(QLatin1String("nothing")))
            probe.frame = plain(QSize(frameSide, frameSide / 2), Qt::red);
        return probe;
    }
    mutable std::atomic_int asked{0};
};

class Pages : public PaneroPageRenderer
{
public:
    Result renderPage(const QString &, int index, int width, bool) const override
    {
        Result result;
        if (index == 0)
            result.page = plain(QSize(width, width * 7 / 5), Qt::white);
        return result;
    }
};
}

class PaneroThumbnailJobTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    Media m_media;
    Pages m_pages;

    PaneroThumbnailJob::File file(const QString &name, const char *mime, const QByteArray &content = "x")
    {
        const QString path = m_dir.filePath(name);
        QFile f(path);
        if (!f.exists() && f.open(QIODevice::WriteOnly))
            f.write(content);
        return {path, QLatin1String(mime)};
    }

    QVector<QImage> pictures(const QVector<PaneroThumbnailJob::File> &files, int size, qreal ratio = 1)
    {
        QVector<QImage> images(files.size());
        int told = 0;
        PaneroThumbnailJob job(files, size, ratio, {&m_media, &m_pages}, nullptr);
        connect(&job, &PaneroThumbnailJob::made, this, [&](int index, const QImage &image) {
            images[index] = image;
            ++told;
        });
        QSignalSpy finished(&job, &PaneroThumbnailJob::finished);
        if (!finished.wait(20000) || told != files.size())
            qWarning("%d of %d files told", told, files.size());
        return told == files.size() ? images : QVector<QImage>();
    }

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void eachKind()
    {
        const QString photo = m_dir.filePath(QStringLiteral("photo.jpg"));
        QVERIFY(plain(QSize(1600, 1000), Qt::blue).save(photo));
        const QVector<QImage> images = pictures({{photo, QStringLiteral("image/jpeg")}, file(QStringLiteral("film.mp4"), "video/mp4"),
                                                 file(QStringLiteral("song.mp3"), "audio/mpeg"), file(QStringLiteral("paper.pdf"), "application/pdf"),
                                                 file(QStringLiteral("words.txt"), "text/plain"), {QString(), QStringLiteral("inode/directory")}}, 96);
        QCOMPARE(images.size(), 6);
        QCOMPARE(images.at(0).size(), QSize(96, 60));
        QVERIFY(qAbs(images.at(0).pixelColor(48, 30).blue() - 255) < 6);
        QCOMPARE(images.at(1).size(), QSize(96, 48));
        QCOMPARE(images.at(1).pixelColor(10, 10), QColor(Qt::red));
        QCOMPARE(images.at(2).size(), QSize(96, 48));
        QCOMPARE(images.at(3).height(), 96); // the whole page, not only its width
        QVERIFY(images.at(3).pixelColor(0, 40) != QColor(Qt::white)); // with an edge
        QCOMPARE(images.at(3).pixelColor(30, 40), QColor(Qt::white));
        QVERIFY(images.at(4).isNull());
        QVERIFY(images.at(5).isNull());
    }

    /// An iPhone's photo and an AVIF one, with KDE's picture formats (dev/windows/kimageformats.sh).
    void newerFormats()
    {
        for (const char *name : {"photo.heic", "photo.avif"}) {
            const QString path = QStringLiteral(PANERO_TEST_FILES "/") + QLatin1String(name);
            if (!QImageReader::supportedImageFormats().contains(QByteArray(name).mid(6)))
                QSKIP("the reader for this format is not installed");
            const QVector<QImage> images = pictures({{path, QStringLiteral("image/heif")}}, 128);
            QCOMPARE(images.size(), 1);
            QCOMPARE(images.at(0).size(), QSize(128, 72));
            const QColor corner = images.at(0).pixelColor(10, 10);
            QVERIFY2(corner.red() > 200 && corner.green() < 60, name);
        }
    }

    void sharpOnAScaledScreen()
    {
        const QVector<QImage> images = pictures({file(QStringLiteral("scaled.mp4"), "video/mp4")}, 100, 1.5);
        QCOMPARE(images.at(0).width(), 150);
        QCOMPARE(images.at(0).devicePixelRatio(), 1.5);
        // larger than the cache's pictures: made in that size
        const QVector<QImage> large = pictures({file(QStringLiteral("scaled.mp4"), "video/mp4")}, 256, 2);
        QCOMPARE(large.at(0).width(), 512);
    }

    void madeOnce()
    {
        const auto film = file(QStringLiteral("once.mp4"), "video/mp4");
        m_media.asked = 0;
        QVERIFY(!pictures({film}, 64).at(0).isNull());
        QVERIFY(!pictures({film}, 96).at(0).isNull());
        QCOMPARE(int(m_media.asked), 1);
        QVERIFY(QFile::exists(PaneroThumbnailCache::cacheFile(film.path)));
    }

    void nothingToShow()
    {
        QVERIFY(pictures({file(QStringLiteral("nothing.mp4"), "video/mp4")}, 64).at(0).isNull());
        QVERIFY(pictures({file(QStringLiteral("broken.jpg"), "image/jpeg")}, 64).at(0).isNull());
        PaneroThumbnailJob job({file(QStringLiteral("alone.mp4"), "video/mp4"), file(QStringLiteral("alone.pdf"), "application/pdf")}, 64, 1, {nullptr, nullptr}, nullptr);
        QSignalSpy made(&job, &PaneroThumbnailJob::made);
        QSignalSpy finished(&job, &PaneroThumbnailJob::finished);
        QVERIFY(finished.wait());
        QCOMPARE(made.count(), 2);
    }

    void onlyTheEnginesNeeded()
    {
        const auto film = file(QStringLiteral("film.mp4"), "video/mp4"), paper = file(QStringLiteral("paper.pdf"), "application/pdf");
        const auto code = file(QStringLiteral("code.ts"), "video/mp2t");
        QVERIFY(PaneroThumbnailJob::needsMedia({paper, film}));
        QVERIFY(!PaneroThumbnailJob::needsMedia({paper, code}));
        QVERIFY(PaneroThumbnailJob::needsPages({film, paper}));
        QVERIFY(!PaneroThumbnailJob::needsPages({film, code}));
    }

    void goneInTheMiddle()
    {
        QVector<PaneroThumbnailJob::File> files;
        for (int i = 0; i < 40; ++i)
            files.append(file(QStringLiteral("gone %1.mp4").arg(i), "video/mp4"));
        int told = 0;
        auto *job = new PaneroThumbnailJob(files, 64, 1, {&m_media, nullptr}, this);
        connect(job, &PaneroThumbnailJob::made, this, [&]() { ++told; });
        delete job;
        QTest::qWait(300);
        QCOMPARE(told, 0);
    }
};

QTEST_MAIN(PaneroThumbnailJobTest)
#include "panerothumbnailjobtest.moc"

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "fixtures.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageWriter>
#include <QColorSpace>
#include <QPainter>
#include <QPainterPath>
#include <QVector>

#include <cmath>

QByteArray orientedJpeg(const QImage &image, int orientation)
{
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "JPEG", 95))
        return {};

    // JPEG APP1: Exif identity, little-endian TIFF and one IFD0 orientation tag.
    QByteArray app1 = QByteArray::fromHex("ffe1002245786966000049492a0008000000010012010300010000000100000000000000");
    app1[28] = char(orientation);
    jpeg.insert(2, app1);
    return jpeg;
}

static bool writeFixture(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return !data.isEmpty() && file.open(QIODevice::WriteOnly | QIODevice::NewOnly)
        && file.write(data) == data.size();
}

bool generateViewerFixtures(const QString &folder, int count)
{
    const QDir dir(folder);
    if (count < 15 || !QDir().mkpath(folder))
        return false;

    const QList<QByteArray> formats{"jpeg", "png", "tiff", "webp", "heic", "avif"};
    const QList<QByteArray> available = QImageWriter::supportedImageFormats();
    for (const QByteArray &format : formats) {
        if (!available.contains(format))
            return false;
    }

    QImage image(320, 200, QImage::Format_RGB32);
    for (int i = 0; i < count - 2; ++i) {
        // Exercise every orientation, then use all codecs on the remaining fixtures.
        const QByteArray format = i < 8 ? QByteArray("jpeg") : formats.at(i % formats.size());
        image.fill(QColor::fromHsv((i * 31) % 360, 150, 205));
        {
            QPainter painter(&image);
            painter.fillRect(0, 0, 120, 80, Qt::red);
            painter.fillRect(220, 130, 100, 70, Qt::blue);
        }
        const QString name = QStringLiteral("%1.%2").arg(i, 5, 10, QLatin1Char('0')).arg(QString::fromLatin1(format));
        QByteArray data;
        if (format == "jpeg") {
            data = orientedJpeg(image, i % 8 + 1);
        } else {
            QBuffer buffer(&data);
            buffer.open(QIODevice::WriteOnly);
            if (!QImageWriter(&buffer, format).write(image))
                return false;
        }
        if (!writeFixture(dir.filePath(name), data))
            return false;
    }

    QImage panorama(20000, 32, QImage::Format_RGB32);
    panorama.fill(Qt::blue);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    return panorama.save(&buffer, "PNG")
        && writeFixture(dir.filePath(QStringLiteral("panorama.png")), png)
        && writeFixture(dir.filePath(QStringLiteral("truncated.jpg")), orientedJpeg(image, 1).left(30));
}

// A synthetic landscape with fine noise, so JPEG files have photo-like sizes
// and decode times. The red block marks the top-left corner.
static QImage photoLike(int width, int height, quint32 seed)
{
    QImage image(width, height, QImage::Format_RGB32);
    if (image.isNull())
        return image;
    QVector<int> waveA(width), waveB(width);
    for (int x = 0; x < width; ++x) {
        const double u = double(x) / width;
        waveA[x] = int(30 * std::sin(u * 12.0));
        waveB[x] = int(25 * std::sin(u * 7.0));
    }
    for (int y = 0; y < height; ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        const double v = double(y) / height;
        quint32 state = seed ^ (quint32(y) * 2654435761u);
        for (int x = 0; x < width; ++x) {
            state = state * 1664525u + 1013904223u;
            const int noise = int((state >> 24) & 31) - 16;
            const int r = int(60 + 150 * v) + waveA[x] + noise;
            const int g = int(110 + 90 * (1 - v)) + waveB[x] + noise;
            const int b = int(200 - 120 * v) + noise;
            line[x] = qRgb(qBound(0, r, 255), qBound(0, g, 255), qBound(0, b, 255));
        }
    }
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(250, 220, 120));
    painter.drawEllipse(QPointF(width * 0.75, height * 0.25), height * 0.08, height * 0.08);
    QPainterPath hills(QPointF(0, height * 0.7));
    hills.cubicTo(width * 0.3, height * 0.5, width * 0.6, height * 0.9, width, height * 0.65);
    hills.lineTo(width, height);
    hills.lineTo(0, height);
    hills.closeSubpath();
    painter.setBrush(QColor(40, 90, 50, 200));
    painter.drawPath(hills);
    painter.fillRect(QRectF(0, 0, width * 0.1, height * 0.1), Qt::red);
    return image;
}

static QByteArray jpegData(const QImage &image)
{
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    return image.save(&buffer, "JPEG", 90) ? jpeg : QByteArray();
}

bool generateLargeFixtures(const QString &folder)
{
    const QDir dir(folder);
    if (!QDir().mkpath(dir.filePath(QStringLiteral("browse"))))
        return false;
    struct Photo {
        const char *name;
        int width;
        int height;
    };
    const Photo photos[] = {{"photo-24mp.jpg", 6000, 4000}, {"photo-45mp.jpg", 8256, 5504}, {"photo-100mp.jpg", 12240, 8160}};
    for (const Photo &photo : photos) {
        if (!writeFixture(dir.filePath(QLatin1String(photo.name)), jpegData(photoLike(photo.width, photo.height, 7))))
            return false;
    }
    // Stored landscape, shown portrait (camera held upright).
    if (!writeFixture(dir.filePath(QStringLiteral("orient6-24mp.jpg")), orientedJpeg(photoLike(6000, 4000, 11), 6)))
        return false;
    QImage wide = photoLike(4000, 3000, 13);
    wide.setColorSpace(QColorSpace(QColorSpace::DisplayP3));
    if (!writeFixture(dir.filePath(QStringLiteral("p3-12mp.jpg")), jpegData(wide)))
        return false;
    // Twelve different 24 MP photos for the browsing benchmark.
    for (int i = 1; i <= 12; ++i) {
        const QString name = QStringLiteral("browse/browse-%1.jpg").arg(i, 2, 10, QLatin1Char('0'));
        if (!writeFixture(dir.filePath(name), jpegData(photoLike(6000, 4000, quint32(100 + i)))))
            return false;
    }
    return true;
}

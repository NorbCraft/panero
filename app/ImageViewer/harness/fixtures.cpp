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
#include <QPainter>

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

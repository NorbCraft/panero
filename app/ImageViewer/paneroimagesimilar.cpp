/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimagesimilar.h"
#include "paneroimagedecoder.h"
#include "paneroimagemetadata.h"

#include <QFileInfo>

#include <algorithm>

namespace
{
QImage greys(const QImage &image, const QSize &size, Qt::AspectRatioMode mode)
{
    return image.scaled(size, mode, Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
}
}

quint64 PaneroImageSimilar::differenceHash(const QImage &image)
{
    if (image.isNull())
        return 0;
    const QImage small = greys(image, QSize(9, 8), Qt::IgnoreAspectRatio);
    quint64 hash = 0;
    int bit = 0;
    for (int y = 0; y < 8; ++y) {
        const uchar *row = small.constScanLine(y);
        for (int x = 0; x < 8; ++x, ++bit) {
            if (row[x] > row[x + 1])
                hash |= quint64(1) << bit;
        }
    }
    return hash;
}

int PaneroImageSimilar::distance(quint64 a, quint64 b)
{
    quint64 bits = a ^ b;
    int count = 0;
    while (bits) {
        bits &= bits - 1;
        ++count;
    }
    return count;
}

double PaneroImageSimilar::sharpness(const QImage &image)
{
    if (image.width() < 3 || image.height() < 3)
        return 0;
    const QImage grey = image.format() == QImage::Format_Grayscale8 ? image : image.convertToFormat(QImage::Format_Grayscale8);
    double sum = 0;
    double squares = 0;
    qint64 count = 0;
    for (int y = 1; y < grey.height() - 1; ++y) {
        const uchar *above = grey.constScanLine(y - 1);
        const uchar *row = grey.constScanLine(y);
        const uchar *below = grey.constScanLine(y + 1);
        for (int x = 1; x < grey.width() - 1; ++x) {
            const double laplacian = 4.0 * row[x] - row[x - 1] - row[x + 1] - above[x] - below[x];
            sum += laplacian;
            squares += laplacian * laplacian;
            ++count;
        }
    }
    const double mean = sum / double(count);
    return squares / double(count) - mean * mean;
}

QVector<QVector<int>> PaneroImageSimilar::groups(const QVector<Photo> &photos, int seconds, int maxDistance)
{
    QVector<int> order;
    for (int i = 0; i < photos.size(); ++i) {
        if (photos.at(i).valid && photos.at(i).taken.isValid())
            order.append(i);
    }
    std::stable_sort(order.begin(), order.end(), [&photos](int a, int b) {
        return photos.at(a).taken < photos.at(b).taken;
    });
    QVector<QVector<int>> result;
    QVector<int> current;
    const auto close = [&result, &current]() {
        if (current.size() >= 2)
            result.append(current);
        current.clear();
    };
    for (int index : qAsConst(order)) {
        if (!current.isEmpty()) {
            const Photo &previous = photos.at(current.last());
            const Photo &photo = photos.at(index);
            const qint64 apart = previous.taken.secsTo(photo.taken);
            if (apart > seconds || distance(previous.hash, photo.hash) > maxDistance)
                close();
        }
        current.append(index);
    }
    close();
    return result;
}

int PaneroImageSimilar::best(const QVector<Photo> &photos, const QVector<int> &group)
{
    int result = group.value(0, -1);
    for (int index : group) {
        if (photos.at(index).sharpness > photos.at(result).sharpness)
            result = index;
    }
    return result;
}

PaneroImageSimilar::Photo PaneroImageSimilar::analyse(const QString &path, QImage *thumbnail, int thumbnailSize)
{
    Photo photo;
    photo.path = path;
    const QFileInfo file(path);
    const PaneroImageFrame frame = PaneroImageDecoder::decode(path, QSize(measureSize, measureSize));
    if (frame.status != PaneroImageFrame::Status::Ready || frame.image.isNull())
        return photo;
    // the same long edge for all, so the sharpness of a group compares alike
    QImage image = frame.image;
    if (qMax(image.width(), image.height()) != measureSize)
        image = image.scaled(QSize(measureSize, measureSize), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (thumbnail)
        *thumbnail = image.scaled(QSize(thumbnailSize, thumbnailSize), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    photo.hash = differenceHash(image);
    photo.sharpness = sharpness(image);
    photo.taken = PaneroImageMetadata::captureForListing(path, file.size(), file.lastModified().toSecsSinceEpoch()).clockTime;
    if (!photo.taken.isValid())
        photo.taken = file.lastModified();
    photo.valid = true;
    return photo;
}

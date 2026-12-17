/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGESIMILAR_H
#define PANEROIMAGESIMILAR_H

#include <QDateTime>
#include <QImage>
#include <QString>
#include <QVector>

/**
 * Similar photos (PH-8, TOOLS-SPEC §4.3): photos taken within seconds of
 * each other whose perceptual hashes are close form a group (a burst, the
 * same view taken again), and the sharpest of a group is suggested. The
 * measures are pure functions (unit-tested); analyse() reads a photo and
 * runs on a worker.
 */
namespace PaneroImageSimilar
{
struct Photo {
    QString path;
    QDateTime taken; ///< the date taken, else the file date
    quint64 hash = 0; ///< differenceHash()
    double sharpness = 0; ///< sharpness()
    bool valid = false; ///< it could be read
};

/// The 64-bit difference hash: the photo in 9 × 8 greys, each bit telling
/// whether a grey is brighter than its right neighbour. Unchanged by size
/// and small changes of exposure.
quint64 differenceHash(const QImage &image);
/// The number of bits two hashes differ in (0–64).
int distance(quint64 a, quint64 b);
/// The variance of the Laplacian of the photo's greys: how sharp its edges
/// are. Only comparable between photos of the same size.
double sharpness(const QImage &image);

/// Groups of two or more photos, each in time order: a photo joins the
/// group of the one before it when taken at most @p seconds later with a
/// hash at most @p maxDistance bits apart. Photos without a time or not
/// read stay out.
QVector<QVector<int>> groups(const QVector<Photo> &photos, int seconds = 10, int maxDistance = 12);
/// The sharpest photo of @p group (an index into @p photos).
int best(const QVector<Photo> &photos, const QVector<int> &group);

/// The long edge photos are measured at, so sharpness compares alike.
constexpr int measureSize = 640;
/// Reads @p path at measureSize and measures it; @p thumbnail, when given,
/// gets the photo at most @p thumbnailSize pixels long. Call from a worker.
Photo analyse(const QString &path, QImage *thumbnail = nullptr, int thumbnailSize = 160);
}

#endif // PANEROIMAGESIMILAR_H

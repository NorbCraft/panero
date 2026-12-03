/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROVIEWERFIXTURES_H
#define PANEROVIEWERFIXTURES_H

#include <QByteArray>

class QImage;
class QString;

/// Generates deterministic JPEG EXIF fixtures without any user photos.
QByteArray orientedJpeg(const QImage &image, int orientation);
bool generateViewerFixtures(const QString &folder, int count);
/// Generates realistic camera-sized photos (24, 45 and 100 MP, EXIF
/// orientation 6, Display P3) and a browse/ series for the benchmark.
bool generateLargeFixtures(const QString &folder);

#endif // PANEROVIEWERFIXTURES_H

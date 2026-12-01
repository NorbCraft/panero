/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROEDITRECIPE_H
#define PANEROEDITRECIPE_H

#include <QImage>
#include <QRectF>

struct PaneroTone {
    int exposure = 0;
    int contrast = 0;
    int saturation = 0;
    int warmth = 0;
    int tint = 0;
    int black = 0;
    int midtone = 50;
    int white = 100;
    bool operator==(const PaneroTone &other) const;
};

struct PaneroEditRecipe {
    PaneroTone tone;
    // Crop is relative to the image after rotation, flips and straightening.
    QRectF crop = QRectF(0, 0, 1, 1);
    int turns = 0;
    bool flipHorizontal = false;
    bool flipVertical = false;
    int straighten = 0;
    QSize fixedPixels;
    int dpi = 0;
    bool operator==(const PaneroEditRecipe &other) const;
};

namespace PaneroImageOps
{
QSize geometrySize(const QSize &source, const PaneroEditRecipe &recipe);
QRect cropPixels(const QSize &geometry, const QRectF &crop);
QRectF fitRatio(const QRectF &crop, const QSize &geometry, double ratio);
PaneroEditRecipe adapt(const PaneroEditRecipe &recipe, const QSize &oldSize, const QSize &newSize);
bool validSize(const QSize &size);
QImage apply(const QImage &image, const PaneroEditRecipe &recipe, bool showCropCanvas = false,
             const QSize &limit = QSize());
}

#endif

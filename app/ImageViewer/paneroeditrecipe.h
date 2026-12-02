/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROEDITRECIPE_H
#define PANEROEDITRECIPE_H

#include <QImage>
#include <QRectF>

/// Light and colour adjustments (dev/REVIEW-2026-12.md 7.4). They work on
/// linear light, so brightening keeps colours and highlights roll off
/// instead of clipping harshly (H6). All zero is the photo unchanged.
struct PaneroTone {
    int exposure = 0; ///< hundredths of a stop, −400…400
    int contrast = 0; ///< −100…100, also the five below
    int highlights = 0;
    int shadows = 0;
    int whites = 0;
    int blacks = 0;
    int temperature = 0; ///< −100 blue … 100 amber
    int tint = 0; ///< −100 green … 100 magenta
    int vibrance = 0;
    int saturation = 0;
    bool operator==(const PaneroTone &other) const;
    bool operator!=(const PaneroTone &other) const
    {
        return !(*this == other);
    }
};

struct PaneroEditRecipe {
    PaneroTone tone;
    // Crop is relative to the image after rotation, flips and straightening.
    QRectF crop = QRectF(0, 0, 1, 1);
    int turns = 0;
    bool flipHorizontal = false;
    bool flipVertical = false;
    int straighten = 0; ///< tenths of a degree, −450…450
    /// Resize (owner, D-038): the saved width in pixels; the height follows
    /// the crop's aspect ratio. 0 keeps the crop's own size.
    int resizeWidth = 0;
    int dpi = 0; ///< resolution written to the file; 0 keeps the photo's
    bool operator==(const PaneroEditRecipe &other) const;
    /// True when only the tone differs (the geometry stage can be reused).
    bool sameGeometry(const PaneroEditRecipe &other) const;
};

namespace PaneroImageOps
{
QSize geometrySize(const QSize &source, const PaneroEditRecipe &recipe);
QRect cropPixels(const QSize &geometry, const QRectF &crop);
/// The saved photo's size: the crop, or the Resize width at the crop's ratio.
QSize outputSize(const QSize &source, const PaneroEditRecipe &recipe);
QRectF fitRatio(const QRectF &crop, const QSize &geometry, double ratio);
PaneroEditRecipe adapt(const PaneroEditRecipe &recipe, const QSize &oldSize, const QSize &newSize);
bool validSize(const QSize &size);
/// Turns, flips, straightens, crops and resizes; no tone. @p limit bounds
/// the result (previews).
QImage geometry(const QImage &image, const PaneroEditRecipe &recipe, bool showCropCanvas = false,
                const QSize &limit = QSize());
/// Applies @p tone to an RGBA64 image in place, on all cores.
void applyTone(QImage &image, const PaneroTone &tone);
QImage apply(const QImage &image, const PaneroEditRecipe &recipe, bool showCropCanvas = false,
             const QSize &limit = QSize());
}

#endif

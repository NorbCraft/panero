/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROEDITRECIPE_H
#define PANEROEDITRECIPE_H

#include "paneromarkup.h"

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
    /// The frame, axis-aligned, in units of the turned photo (its width and
    /// height are 1). Straightening turns the photo about its centre under
    /// the frame, so a frame may reach beyond 0…1 but always lies inside the
    /// turned photo (PaneroImageOps::cropInside).
    QRectF crop = QRectF(0, 0, 1, 1);
    int turns = 0;
    bool flipHorizontal = false;
    bool flipVertical = false;
    int straighten = 0; ///< tenths of a degree, −450…450
    /// Resize (owner, D-038): the saved width in pixels; the height follows
    /// the crop's aspect ratio. 0 keeps the crop's own size.
    int resizeWidth = 0;
    int dpi = 0; ///< resolution written to the file; 0 keeps the photo's
    /// Sharpen (V5): 0…100, an unsharp mask on the finished photo.
    int sharpen = 0;
    /// Noise reduction (D-042): 0…100 each, before the tone stage.
    int noise = 0; ///< brightness noise, edge-preserving
    int colourNoise = 0; ///< colour blotches
    /// Markup (PH-5): drawn over the finished photo, in the units of the
    /// crop (the turned photo), so it stays on its place when the frame
    /// changes and turns and flips with the photo. Not part of Paste Edit.
    PaneroMarkup markup;
    bool operator==(const PaneroEditRecipe &other) const;
    /// True when only the tone, Sharpen or the markup differs (the geometry
    /// stage can be reused).
    bool sameGeometry(const PaneroEditRecipe &other) const;
};

namespace PaneroImageOps
{
/// The photo after its quarter turns: the frame of reference of the crop.
QSize orientedSize(const QSize &source, const PaneroEditRecipe &recipe);
/// The whole straightened photo in the oriented photo's pixels (it reaches
/// beyond the photo's box when turned): what the crop tool shows.
QRect canvasArea(const QSize &oriented, int straighten);
/// True when all of @p crop lies on the photo turned by @p straighten.
bool cropInside(const QSizeF &oriented, int straighten, const QRectF &crop);
/// @p crop made only as much smaller as needed to lie on the photo, about
/// its centre and keeping its proportions (its centre moves onto the photo first).
QRectF fitInside(const QSizeF &oriented, int straighten, const QRectF &crop);
/// The largest centred frame with @p ratio (width/height in pixels; 0: the
/// photo's own) that lies on the turned photo.
QRectF largestCrop(const QSizeF &oriented, int straighten, double ratio);
/// The frame furthest on the way from @p from (inside) to @p to that is inside.
QRectF limitCrop(const QSizeF &oriented, int straighten, const QRectF &from, const QRectF &to);
/// @p crop in pixels of the oriented photo, rounded inwards.
QRect cropPixels(const QSize &oriented, const QRectF &crop);
/// The pixels the recipe keeps (its crop made to fit), in the oriented photo's pixels.
QRect cropArea(const QSize &source, const PaneroEditRecipe &recipe);
/// The saved photo's size: the crop, or the Resize width at the crop's ratio.
QSize outputSize(const QSize &source, const PaneroEditRecipe &recipe);
/// The largest frame with @p ratio inside @p crop, centred on it.
QRectF fitRatio(const QRectF &crop, const QSize &oriented, double ratio);
PaneroEditRecipe adapt(const PaneroEditRecipe &recipe, const QSize &oldSize, const QSize &newSize);
/// @p recipe turned a quarter to the right (@p step 1) or left (−1); the
/// frame turns with the photo (Edit's Crop and the print crop, D-053).
PaneroEditRecipe turned(const PaneroEditRecipe &recipe, int step);
/// @p recipe mirrored left and right (@p horizontal) or top and bottom; the
/// frame and the angle follow.
PaneroEditRecipe flipped(const PaneroEditRecipe &recipe, bool horizontal);
/// @p recipe with another angle (tenths of a degree), for a photo of @p source pixels: the markup
/// stays on what it was drawn on. The crop frame is the caller's.
PaneroEditRecipe straightened(const PaneroEditRecipe &recipe, const QSize &source, int straighten);
/// @p recipe with the turns, flips, angle and crop of @p other; its markup stays on what it was drawn on.
PaneroEditRecipe withGeometryOf(const PaneroEditRecipe &recipe, const PaneroEditRecipe &other, const QSize &source);
/// True when the whole-photo path can make an image this size (64 MP).
bool validSize(const QSize &size);
/// True when the editor can save an image this size (256 MP, in bands).
bool savableSize(const QSize &size);
/// Turns, flips, straightens, crops and resizes; no tone. @p limit bounds
/// the result (previews).
QImage geometry(const QImage &image, const PaneroEditRecipe &recipe, bool showCropCanvas = false,
                const QSize &limit = QSize());
/// Applies @p tone to an RGBA64 image in place, on all cores.
void applyTone(QImage &image, const PaneroTone &tone);
/// Reduces noise in an RGBA64 image in place: @p luminance smooths
/// brightness noise and keeps edges, @p colour smooths colour blotches.
void applyNoise(QImage &image, int luminance, int colour);
/// Sharpens an RGBA64 image in place (unsharp mask, radius about one
/// pixel); @p amount 0…100.
void applySharpen(QImage &image, int amount);
/// Auto Light (V5): @p tone with Exposure, Highlights, Shadows, Whites and
/// Blacks chosen for @p image (the cropped photo before tone); the other
/// fields stay. Only sets the sliders, so every change can be seen and undone.
PaneroTone autoLight(const QImage &image, const PaneroTone &tone);
/// Auto Colour (V5): @p tone with Temperature and Tint that make the
/// photo's mid-tones neutral on average, and some Vibrance for muted photos.
PaneroTone autoColour(const QImage &image, const PaneroTone &tone);
/// Where the turned photo's units (0…1 each way, the crop's and the
/// markup's) lie on @p output, an image of the recipe made from a photo of
/// @p source pixels (@p showCropCanvas: the crop tool's whole photo).
QRectF markupFrame(const QSize &source, const PaneroEditRecipe &recipe, const QSize &output, bool showCropCanvas = false);
/// Paints the recipe's markup on @p image, made from a photo of @p source pixels. @p photoPixel:
/// the pixels of @p image for one of the finished photo (a small preview; PaneroMarkupOps::paint()).
void applyMarkup(QImage &image, const QSize &source, const PaneroEditRecipe &recipe, bool showCropCanvas = false, double photoPixel = 1);
QImage apply(const QImage &image, const PaneroEditRecipe &recipe, bool showCropCanvas = false,
             const QSize &limit = QSize());
/// The saved photo: apply() for photos up to 64 megapixels; larger ones in
/// bands of @p bandRows rows (default 512), reading the decoded photo as it
/// is, so a 100 MP photo needs about the photo and the result in memory.
/// Larger results keep 8 bits per channel unless the photo has 16; a resize
/// that makes a large photo smaller uses Qt's area-averaging scaler.
/// @p bandRows > 0 forces bands (tests). Null when too large (256 MP).
QImage render(const QImage &image, const PaneroEditRecipe &recipe, int bandRows = 0);
}

#endif

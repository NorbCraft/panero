/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGEROTATE_H
#define PANEROIMAGEROTATE_H

#include "paneroimagesaver.h"

/**
 * Rotating a photo in place from View mode (dev/REVIEW-2026-12.md 7.5,
 * D-036 Q2 and Q3). Every in-place method keeps the photo's quality:
 *
 * - JPEG: the compressed data is turned without decoding (TurboJPEG, perfect
 *   transforms only) and the EXIF Orientation becomes 1; when the photo's
 *   size does not allow a perfect transform, only the Orientation tag
 *   changes;
 * - PNG, BMP, single-page TIFF and lossless WebP: decoded, turned and
 *   encoded again, and kept only if the result has exactly the same pixels.
 *
 * Each write uses the safe sequence of PaneroImageSave::commit(). Photos that
 * cannot be turned in place this way (HEIC, AVIF, lossy WebP, JPEG XL, RAW,
 * animations, read-only, network and cloud folders) are rotated in Edit
 * mode and saved as a copy (Q2).
 */
namespace PaneroImageRotate
{
struct Plan {
    bool inPlace = false;
    /// Why the photo is rotated in Edit instead; shown in the tooltip.
    QString reason;
};

enum class Applied {
    None,
    Pixels, ///< lossless transform of the JPEG data, Orientation reset to 1
    OrientationTag, ///< only the EXIF Orientation changed
    Reencoded, ///< decoded and encoded again with identical pixels
};

struct Result {
    QString error;
    bool sourceChanged = false;
    Applied applied = Applied::None;
    /// The rotated file as it is now on disk (for the next turn or Undo).
    PaneroImageSave::Source after;
};

/// Run on a worker; reads the file header. @p source comes from
/// PaneroImageSave::inspect().
Plan plan(const PaneroImageSave::Source &source);

/// Run on a worker. Turns the photo, as it is displayed, by @p quarterTurns
/// × 90° clockwise (negative: counter-clockwise). Refuses to write when the
/// file changed since @p source was read.
Result rotate(const PaneroImageSave::Source &source, int quarterTurns);

/// A PNG with an animation (APNG): saving it keeps only its first picture.
bool animatedPng(const QString &path);

/// EXIF orientation (1–8) after turning a photo with orientation @p orientation
/// by @p quarterTurns clockwise. Exposed for tests.
int turnedOrientation(int orientation, int quarterTurns);
}

#endif // PANEROIMAGEROTATE_H

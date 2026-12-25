/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGERATING_H
#define PANEROIMAGERATING_H

#include "paneroimagesaver.h"

#include <QString>

/**
 * Star ratings (PH-7, D-057 PH2): XMP Rating, which other programs read.
 * JPEG, PNG, TIFF and WebP hold it themselves; other formats (RAW, HEIC …)
 * keep it in `NAME.EXT.xmp` next to the photo, as darktable and digiKam do.
 * A photo is written as rotation writes it (D-041): a staged copy whose
 * rating and pixels are checked, the file date one second later, then one
 * rename over the original. Run write() on a worker.
 */
namespace PaneroImageRating
{
struct Result {
    QString error;
    bool sourceChanged = false;
    /// The photo as it is now on disk (size and date after the write).
    PaneroImageSave::Source after;
    int before = 0; ///< the stars it had
};

/// Why @p path cannot be rated (empty when it can): cloud and network
/// folders, read-only folders or files.
QString unavailableReason(const QString &path);
/// Sets @p stars (0 removes the rating) for the photo @p source describes.
Result write(const PaneroImageSave::Source &source, int stars);
/// "★★★☆☆" for 3, or an empty string for 0.
QString starText(int stars);
}

#endif // PANEROIMAGERATING_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPRINTRENDER_H
#define PANEROPRINTRENDER_H

#include "paneroprintlayout.h"

#include <QHash>
#include <QImage>

#include <functional>

class QPainter;
class QPrinter;

/// Prepares photos and paints sheets for the printer, PDF and image files.
/// Everything here may run in a worker thread (Qt allows painting on
/// QImage, QPrinter and QPdfWriter outside the GUI thread). Originals are
/// only read.
namespace PaneroPrintRender
{
struct Photo {
    QImage image; ///< sRGB, turned upright, with a saved edit applied
    QSize pixels; ///< the photo's full size as it prints
    bool edited = false; ///< a saved edit (RAW sidecar) was applied
    QString error;
};

/// Decodes @p path within @p bounds (empty: full resolution) and applies a
/// saved RAW edit, as the viewer shows the photo.
Photo load(const QString &path, const QSize &bounds);

/// The part of @p photo inside the item's frame, scaled to @p ppi at most
/// (never enlarged). With @p wholeFrame and "fit", the white bands are
/// part of the image, so it has the frame's exact shape.
QImage cut(const QImage &photo, const PaneroPrintItem &item, double ppi, bool wholeFrame = false);

/// Images for paintSheet(): whole photos (preview; their crop is taken
/// while painting) or already cut ones (output).
struct Images {
    QHash<int, QImage> byItem;
    bool cut = false;
};

/// Paints @p sheet (guides, then photos) on @p painter, whose coordinates
/// must be millimetres from the paper's top-left corner.
void paintSheet(QPainter &painter, const PaneroPrintLayout &layout, int sheet, const Images &images);

/// Progress: (done, total); returning false cancels.
using Progress = std::function<bool(int, int)>;

/// Full-resolution cut images of all items (one per item), as printed.
/// Empty with @p error set when a photo cannot be read.
Images prepare(const PaneroPrintLayout &layout, const Progress &progress, QString *error, bool wholeFrame = false);

/// Writes all sheets as a PDF to @p file. Returns an error text or empty.
QString writePdf(const PaneroPrintLayout &layout, const QString &file, const Progress &progress);
/// Writes each photo as its own JPEG into @p folder (copies once each), or
/// each sheet with @p sheets. @p written gets the file paths.
QString writeImages(const PaneroPrintLayout &layout, const QString &folder, bool sheets, const Progress &progress,
                    QStringList *written = nullptr);
/// Prints all sheets on @p printer (already set up by the window).
QString print(QPrinter *printer, const PaneroPrintLayout &layout, const Progress &progress);

/// Sets up @p printer for @p layout: full page, the paper, no margins, and
/// CUPS told not to scale (print-scaling=none).
void setUpPrinter(QPrinter *printer, const PaneroPrintLayout &layout);

/// A sheet to check the printer's accuracy: 10 cm rulers and a 10 × 15 cm
/// frame. @p dotsPerMm is the device's resolution.
void paintTestSheet(QPainter &painter, const PaneroPrintLayout &layout, double dotsPerMm);

/// A file name that does not exist yet in @p folder: "name.jpg",
/// "name (2).jpg", …
QString freeName(const QString &folder, const QString &baseName, const QString &suffix);
}

#endif

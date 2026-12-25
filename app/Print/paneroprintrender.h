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
    QString error; ///< why it cannot be read; may be empty
};

/// Decodes @p path within @p bounds (empty: full resolution) and applies a
/// saved RAW edit, as the viewer shows the photo.
Photo load(const QString &path, const QSize &bounds);

/// "beach.jpg" could not be read, nothing was printed or saved, and @p reason.
QString unreadable(const QString &path, const QString &reason);

/// The part of @p photo inside the item's frame, scaled to @p ppi at most
/// (never enlarged). With @p wholeFrame and "fit", the white bands are
/// part of the image, so it has the frame's exact shape.
QImage cut(const QImage &photo, const PaneroPrintItem &item, double ppi, bool wholeFrame = false);

/// Images for paintSheet(): each item's cut() image (small ones for the
/// preview, full ones for the output).
struct Images {
    QHash<int, QImage> byItem;
};

/// Paints @p sheet (guides, then photos) on @p painter, whose coordinates
/// must be millimetres from the paper's top-left corner.
void paintSheet(QPainter &painter, const PaneroPrintLayout &layout, int sheet, const Images &images);

/// Progress: (done, total); returning false cancels.
using Progress = std::function<bool(int, int)>;

/// Full-resolution cut images of all items (one per item), as printed. All at once: for
/// a few photos; the outputs below read them sheet by sheet.
/// Empty with @p error set when a photo cannot be read.
/// @p ppi: the output resolution (photos with more pixels are reduced to it).
Images prepare(const PaneroPrintLayout &layout, const Progress &progress, QString *error, bool wholeFrame = false,
               double ppi = PaneroPrintLayout::outputPpi);

/// Writes all sheets as a PDF to @p file at @p ppi (DOC-4: 300 for the
/// original quality, less for a smaller file). Returns an error text or empty.
/// @p title: the document's title; empty: the name of @p file.
QString writePdf(const PaneroPrintLayout &layout, const QString &file, const Progress &progress, double ppi = PaneroPrintLayout::outputPpi,
                 const QString &title = QString());
/// The PDF that goes to the printer: as writePdf(), but a landscape sheet is turned a quarter
/// clockwise onto an upright page (D-058 L1), and with @p grey everything is black and white.
QString writeForPrinter(const PaneroPrintLayout &layout, const QString &file, const Progress &progress, const QString &title, bool grey);
/// Writes each photo as its own JPEG (copies once each), or each sheet with
/// @p sheets, to @p files in order: one per photo or sheet (imageCount()).
/// With @p keepExisting a file that exists stays and the new one gets a free
/// name ("name (2).jpg"); otherwise it is replaced. @p written gets the paths.
QString writeImages(const PaneroPrintLayout &layout, const QStringList &files, bool sheets, bool keepExisting, const Progress &progress,
                    QStringList *written = nullptr);
/// How many JPEG files writeImages() writes: one per photo, or per sheet.
int imageCount(const PaneroPrintLayout &layout, bool sheets);
/// Gives @p take one picture of the whole paper after the other at @p ppi; an error text
/// from it ends the work. @p upright: as writeForPrinter(), a landscape sheet is turned.
QString eachSheet(const PaneroPrintLayout &layout, double ppi, bool upright, const Progress &progress,
                  const std::function<QString(int sheet, const QImage &picture)> &take);

/// Sets up @p printer for @p layout: full page, the paper upright (a
/// landscape sheet is turned by writeForPrinter()), no margins, and CUPS told not to
/// scale (print-scaling=none).
void setUpPrinter(QPrinter *printer, const PaneroPrintLayout &layout);


/// A file name that does not exist yet in @p folder: "name.jpg",
/// "name (2).jpg", …
QString freeName(const QString &folder, const QString &baseName, const QString &suffix);
/// The files a save writes (D-054 S2): "name.suffix" for one file, else
/// "name 1.suffix", "name 2.suffix", … in @p folder.
QStringList plannedNames(const QString &folder, const QString &name, const QString &suffix, int count);
}

#endif

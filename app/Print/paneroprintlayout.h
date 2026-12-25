/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPRINTLAYOUT_H
#define PANEROPRINTLAYOUT_H

#include "../ImageViewer/paneroeditrecipe.h"

#include <QMarginsF>
#include <QPageSize>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QVector>

/// A photo size or paper size from the lists the user picks from. Sizes are
/// stored short side first (portrait); the frame's orientation is separate.
struct PaneroPrintPreset {
    QString key; ///< stable, for the settings ("10x15", "a4", "page", "custom")
    QString label; ///< "10 × 15"
    QString detail; ///< the real size: "10.2 × 15.2 cm · 4 × 6 in"
    QSizeF mm; ///< short side first
};

/// A paper: the page of the PDF or the print job.
struct PaneroPrintPaper {
    QString key; ///< QPageSize key (for printers the printer's own, e.g. "A4.Borderless")
    QString label;
    QSizeF mm; ///< portrait (short side first)
    QMarginsF minimumMargins; ///< mm the printer cannot print; 0 for PDF, images and Borderless
    bool borderless = false;
    QPageSize page; ///< the printer's own page size, when it comes from a printer
    int windowsId = 0; ///< Windows' or its driver's number of the paper, for a printer there
    QPageSize pageSize() const;
};

namespace PaneroPrintSizes
{
/// The preset photo sizes (D-052): 9 × 13, 10 × 15, 13 × 18, 15 × 20 at
/// their real (inch) sizes and the passport photo. The panel adds "page"
/// (Fill the paper, the whole sheet) and "custom".
QVector<PaneroPrintPreset> photoSizes();
/// Papers for PDF and images (printers list their own).
QVector<PaneroPrintPaper> papers();
/// The paper for @p pageSize as printers report it, with at least
/// PaneroPrintLayout::printerEdgeMm() at the right and bottom unless borderless.
PaneroPrintPaper paperFor(const QPageSize &pageSize, const QMarginsF &minimumMarginsMm);
/// The paper with the number @p id of a printer in Windows; a printer that reaches every edge
/// (borderless set in its own settings, a printer that writes a PDF) keeps none.
PaneroPrintPaper windowsPaper(int id, const QString &name, const QSizeF &mm, const QMarginsF &minimumMarginsMm);
/// "10 × 15 cm", "3.5 × 4.5 cm", or "4 × 6 in" when @p inches.
QString label(const QSizeF &mm, bool inches = false);
/// "10x15cm" for file names.
QString fileTag(const QSizeF &mm);
}

/// One photo of the print: its size, crop and copies.
struct PaneroPrintItem {
    int id = 0;
    QString path;
    QString name; ///< file name, for messages
    /// Pixels of the photo as it prints (after its own orientation and a
    /// saved edit), before the print's own turns.
    QSize pixels;
    QString sizeKey = QStringLiteral("10x15");
    QSizeF sizeMm = QSizeF(101.6, 152.4); ///< short side first; for "page" the printable area
    bool landscape = false; ///< the frame's long side is horizontal
    bool fit = false; ///< whole photo inside the frame (white bands) instead of filling it
    int copies = 1;
    /// The print crop (D-053: Edit's Crop, only for this print): quarter
    /// turns, flips, the angle, and the frame in units of the turned photo.
    int turns = 0;
    bool flipHorizontal = false;
    bool flipVertical = false;
    int straighten = 0; ///< tenths of a degree
    QRectF userCrop; ///< empty: the largest centred frame of the print's shape
    bool cropped = false; ///< the user finished the crop step for it

    /// The photo after the print's turns, in pixels.
    QSize orientedPixels() const;
    /// The frame as seen (width × height) in mm.
    QSizeF frameMm() const;
    /// The part of the turned photo inside the frame, in its units (as
    /// PaneroEditRecipe::crop): the user's frame made to the print's shape
    /// (same centre and area) or the largest centred one; for "fit" the
    /// whole photo.
    QRectF crop() const;
    /// Turns, flips, the angle and crop(), for PaneroImageOps::geometry().
    PaneroEditRecipe recipe() const;
    /// The photo's area inside the frame in mm, relative to the frame
    /// (the whole frame unless "fit").
    QRectF imageRectMm() const;
    /// Pixels per inch of the photo at this size.
    double ppi() const;
};

/// Where one copy of a photo lies on a sheet.
struct PaneroPrintPlacement {
    int item = 0; ///< PaneroPrintItem::id
    int copy = 0;
    int sheet = 0;
    QPointF topLeftMm; ///< from the paper's top-left corner
    bool turned = false; ///< the frame is placed turned by 90° to fit better
};

/// The whole print: photos, paper, margins and the sheets with the photos
/// on them. Pure data, no widgets (unit-tested offscreen).
class PaneroPrintLayout
{
public:
    enum Problem {
        None = 0,
        Outside = 1, ///< partly outside the printable area
        Overlap = 2, ///< on another photo
        TooLarge = 4, ///< larger than the printable area, at any turn
    };

    // Below 150 ppi a print may look soft, below 100 blurry.
    static constexpr double softPpi = 150;
    static constexpr double blurryPpi = 100;
    /// Output resolution: photos with more pixels are reduced to it.
    static constexpr double outputPpi = 300;
    /// Rounding of printers' paper sizes (a 100 × 150 mm paper is reported
    /// as 99.8 × 149.9 mm): a photo this much larger still fits.
    static constexpr double toleranceMm = 0.5;
    /// Kept free at the right and the bottom of a printer's page (as it
    /// leaves the printer) unless borderless (D-058 E1).
    static constexpr double printerEdgeMm() { return 6; }

    PaneroPrintPaper paper;
    bool landscapePaper = false;
    /// Panero's own margin (D-052: none; the printer's minimum still applies).
    double marginMm = 0;
    double spacingMm = 0; ///< D-052: photos touch, one cut between two
    bool cutGuides = true;
    bool centred = true;

    QVector<PaneroPrintItem> items;
    QVector<PaneroPrintPlacement> placements;
    int sheets = 1;
    /// After the user moved a photo: changes keep the positions.
    bool manual = false;
    /// Print… (D-053 S2): each photo on its own sheets; only copies of the
    /// same photo share a sheet.
    bool separatePhotos = false;

    QSizeF paperMm() const;
    /// The area photos may use, from the paper's top-left corner.
    QRectF printableMm() const;
    QMarginsF marginsMm() const;

    PaneroPrintItem *item(int id);
    const PaneroPrintItem *item(int id) const;
    int addItem(const QString &path, const QSize &pixels, const QString &sizeKey, const QSizeF &sizeMm);
    void removeItem(int id);
    /// Sizes of "page" items follow the printable area; call after paper or
    /// margin changes.
    void updatePageItems();

    /// The frame of @p placement on its sheet, in mm.
    QRectF rectMm(const PaneroPrintPlacement &placement) const;

    /// Makes the placements match the items' copies. New copies are
    /// placed in free space when manual (or arranged otherwise).
    void syncPlacements();
    /// Packs every copy onto as few sheets as possible.
    void arrange();
    /// Moves @p index to @p topLeftMm, snapped to the margins and the other
    /// photos within @p snapMm; makes the layout manual.
    void move(int index, const QPointF &topLeftMm, double snapMm = 2);

    /// Items larger than the printable area get the largest frame of the
    /// same shape that fits (whole mm, rounded down; size "custom"). Only
    /// when the user asks ("Make It Fit"). Returns how many changed.
    int shrinkToFit();

    /// Problem flags of @p index.
    int problems(int index) const;
    /// True when every copy lies inside the printable area, on no other.
    bool printable() const;
    /// Items with a print below softPpi.
    QVector<int> lowResolution() const;

private:
    int m_nextId = 1;
    int indexOfItem(int id) const;
    bool fitsAt(const QRectF &rect, int sheet, int ignore) const;
    bool placeInFreeSpace(PaneroPrintPlacement &placement);
};

#endif

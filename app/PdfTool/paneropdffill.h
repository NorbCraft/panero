/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFFILL_H
#define PANEROPDFFILL_H

#include "paneropdfdocument.h"

#include <QImage>
#include <QList>
#include <QRectF>
#include <QSizeF>
#include <QString>

/**
 * Fill & Sign's file work (TOOLS-SPEC §2.2, DOC-5/6/7), without widgets, so
 * it runs on a worker and is unit-tested:
 *
 * - a signature is a picture placed on a page. On save it becomes part of
 *   the page (flattened): Panero draws the pictures on an overlay PDF, one
 *   page per signed page at the page's size as displayed, and qpdf lays
 *   that over the pages (`--overlay`; qpdf turns it with a page's /Rotate).
 *   It is not a digital signature (no certificate);
 * - the signatures the user made are kept as PNG files in Panero's data
 *   folder, readable by the user only;
 * - write() puts field values and notes into a copy (Poppler, through
 *   PaneroPdfDocument::writeChanges), lays the signatures over it, and
 *   checks the result before anyone replaces the original with it.
 *
 * Poppler stays in paneropdfdocument.cpp (the one file that includes it).
 */
namespace PaneroPdfFill
{
struct Signature {
    int page = -1;
    QRectF area; ///< normalized to the page as displayed
    QImage image; ///< the signature on a transparent background
};

/// Writes @p source with @p changes and @p signatures to @p target (which
/// must not be @p source) and checks that the result opens, has the same
/// pages and holds the values. A protected PDF keeps its protection. @p qpdf
/// is the qpdf program, needed only for signatures and for a protected PDF.
/// Run on a worker. Empty when done, else why not.
QString write(const QString &source, const PaneroPdfDocument::Changes &changes, const QList<Signature> &signatures, const QString &target,
              const QString &qpdf);

/// The overlay: a page of @p pageSizes (points, as displayed) for each
/// signed page, in page order, with its signatures. @p pages gets the
/// document's page numbers (from 0) of those overlay pages.
QString writeOverlay(const QList<QSizeF> &pageSizes, const QList<Signature> &signatures, const QString &target, QList<int> *pages);

/// A signature from a photo of one on paper: pixels lighter than
/// @p threshold (0–255) become transparent, darker ones keep their colour
/// with an opacity that grows with their darkness; then trimmed().
QImage fromPhoto(const QImage &photo, int threshold);
/// @p image cut to its visible part with a small margin, and reduced to at
/// most 1600 pixels wide. A null image when nothing is visible.
QImage trimmed(const QImage &image);

/// The folder of the saved signatures (created readable by the user only).
QString signatureFolder();
/// The saved signatures, newest first, as file paths.
QStringList signatures();
/// Saves @p image as a new signature; returns its path, or empty with
/// @p error set.
QString addSignature(const QImage &image, QString *error);
/// Deletes a saved signature (only a file in signatureFolder()).
bool removeSignature(const QString &path);
}

#endif // PANEROPDFFILL_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFPHOTOPAGE_H
#define PANEROPDFPHOTOPAGE_H

#include <QSizeF>
#include <QString>
#include <QStringList>

/**
 * Photos as pages (TOOLS-SPEC §2.1, Pages mode's Insert… "from photos"):
 * a photo written as a one-page PDF, which the Pages mode then inserts like
 * any other PDF. The page has the size of the pages around it, turned to
 * the photo's orientation; the photo is fitted whole inside a margin and
 * centred, at no more than the given resolution. No widgets: it runs on a
 * worker and is unit-tested.
 */
namespace PaneroPdfPhotoPage
{
/// The photo types Insert… offers, as name filters ("*.jpg", "*.JPG", …).
QStringList nameFilters();
/// @p path has one of those suffixes.
bool isPhoto(const QString &path);
/// Writes the photo at @p photo as a one-page PDF to @p output. @p pageSize
/// in points (A4 when empty), turned to the photo's orientation; @p marginMm
/// around the photo; the photo is reduced to at most @p ppi on the page (its
/// orientation from the camera applied). Returns an error text, or empty.
QString write(const QString &photo, QSizeF pageSize, const QString &output, double marginMm = 10, int ppi = 300);
}

#endif // PANEROPDFPHOTOPAGE_H

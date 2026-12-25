/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFAPPEARANCE_H
#define PANEROPDFAPPEARANCE_H

#include <QByteArray>
#include <QColor>
#include <QList>
#include <QPainterPath>
#include <QRectF>
#include <QSizeF>
#include <QString>

/**
 * How a note looks, written into the PDF (review 6-1, 6-2). Poppler stores a
 * note without its appearance (/AP) and draws it itself; printing (CUPS'
 * pdftopdf) and some readers leave such a note out. add() gives the notes
 * Poppler has just written their appearance, as an incremental update: the
 * bytes before it stay as they are.
 *
 * Everything is a path, the letters too: the same picture everywhere, also
 * where the font has no "ő" or "€". The note's words stay in its /Contents.
 */
namespace PaneroPdfAppearance
{
struct Look {
    QByteArray name; ///< the annotation's /NM: letters, digits, "-"
    QRectF box; ///< what the annotation's /Rect covers: points of the page as displayed, y down
    QSizeF page; ///< the page as displayed, in points
    int turns = 0; ///< the page's /Rotate in quarter turns clockwise: the note stands upright on it
    QByteArray content; ///< from fill() and stroke()
    bool multiply = false; ///< a marker: what is below stays visible
    double inset = 0; ///< a rectangle's or ellipse's distance from the box's edge (/RD)
};

/// @p path (points of the page as displayed, y down) filled, or drawn with a round pen.
QByteArray fill(const QPainterPath &path, const QColor &colour, const QSizeF &page);
QByteArray stroke(const QPainterPath &path, const QColor &colour, double width, const QSizeF &page);

/// Adds @p looks to the annotations of these names in @p file, a PDF as Poppler
/// writes it, not encrypted, and shows the check boxes named in @p off as not ticked
/// (/AS). Empty when done, else why not (then the file is as it was).
QString add(const QString &file, const QList<Look> &looks, const QList<QByteArray> &off = QList<QByteArray>());
}

#endif // PANEROPDFAPPEARANCE_H

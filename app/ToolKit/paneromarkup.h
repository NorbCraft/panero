/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMARKUP_H
#define PANEROMARKUP_H

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

class QPainter;

/**
 * Markup (PH-5, TOOLS-SPEC §4.3): arrows, rectangles, ellipses, text, a
 * highlighter and blurred or pixelated areas drawn over a photo, and later
 * over a PDF page (DOC-7). An item's points are in units of the frame it is
 * drawn on (0…1 each way), so it scales with the photo; line widths and text
 * sizes follow the frame's short edge.
 */
struct PaneroMarkupItem {
    enum class Kind { Arrow, Rectangle, Ellipse, Text, Highlight, Blur, Pixelate };
    Kind kind = Kind::Arrow;
    /// Two corners (a shape, an area), the tail and the head (an arrow), the
    /// stroke (the highlighter), the top left of the text.
    QVector<QPointF> points;
    QColor colour = QColor(230, 40, 40);
    int width = 2; ///< 1 thin, 2 medium, 3 thick
    QString text;
    /// A shape or an area turned about its own middle, in degrees clockwise (the photo under it
    /// was straightened).
    double angle = 0;

    bool operator==(const PaneroMarkupItem &other) const;
    bool operator!=(const PaneroMarkupItem &other) const
    {
        return !(*this == other);
    }
};

using PaneroMarkup = QVector<PaneroMarkupItem>;

namespace PaneroMarkupOps
{
/// The line width in pixels on a frame of @p size.
double lineWidth(const PaneroMarkupItem &item, const QSizeF &size);
/// The text's pixel size on a frame of @p size.
double textSize(const PaneroMarkupItem &item, const QSizeF &size);
/// The item's box in frame units (selection, hit tests); text needs the
/// frame's @p size to measure.
QRectF bounds(const PaneroMarkupItem &item, const QSizeF &size);
/// The item under @p point (frame units), the topmost first; -1 for none.
int itemAt(const PaneroMarkup &items, const QPointF &point, const QSizeF &size);
/// @p item moved by @p offset (frame units).
PaneroMarkupItem moved(const PaneroMarkupItem &item, const QPointF &offset);
/// @p items turned by @p degrees clockwise about the middle of a frame of @p size, with the
/// picture under them: shapes and areas keep their size and lie as the picture does, texts stay
/// upright. Turning back gives the same items.
PaneroMarkup rotated(const PaneroMarkup &items, double degrees, const QSizeF &size);

/// Paints @p items over @p target (the frame, on @p painter); blurred and
/// pixelated areas take their pixels from @p source, which is shown at
/// @p sourceArea (an empty one: all of @p target). @p photoPixel: how many of its pixels one
/// pixel of the photo has (below 1 in a small preview), so that what a covered area hides is the
/// same in the preview and in the saved photo.
void paint(QPainter &painter, const QRectF &target, const PaneroMarkup &items, const QImage &source,
           const QRectF &sourceArea = QRectF(), double photoPixel = 1);
/// Paints @p items into @p image, the whole frame.
void apply(QImage &image, const PaneroMarkup &items);

/// For storing (the edit's settings, tests).
QString toJson(const PaneroMarkup &items);
PaneroMarkup fromJson(const QString &json);
}

#endif // PANEROMARKUP_H

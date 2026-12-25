/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCOLOURS_H
#define PANEROCOLOURS_H

#include <QColor>
#include <QImage>
#include <QPalette>
#include <QPixmap>

#include <cmath>

/**
 * Colours one can read (review 10-1, 10-6). The measure is the contrast ratio of WCAG 2:
 * 4.5 for text that says something, 3 for what is off and for the edges of boxes.
 */
namespace PaneroColours
{
constexpr double Readable = 4.5;
constexpr double Visible = 3.0;

inline double luminance(const QColor &colour)
{
    const auto part = [](double value) { return value <= 0.03928 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4); };
    return 0.2126 * part(colour.redF()) + 0.7152 * part(colour.greenF()) + 0.0722 * part(colour.blueF());
}

inline double ratio(const QColor &a, const QColor &b)
{
    const double la = luminance(a), lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}

/// @p share of @p a, the rest of @p b.
inline QColor mix(const QColor &a, const QColor &b, double share)
{
    return QColor(qRound(a.red() * share + b.red() * (1 - share)), qRound(a.green() * share + b.green() * (1 - share)),
                  qRound(a.blue() * share + b.blue() * (1 - share)));
}

/// @p ink, moved towards black or white as far as it takes to be read on @p ground.
inline QColor readable(const QColor &ink, const QColor &ground, double wanted = Readable)
{
    const QColor end = luminance(ground) > 0.18 ? QColor(Qt::black) : QColor(Qt::white);
    for (int step = 0; step <= 20; ++step) {
        const QColor colour = mix(end, ink, step / 20.0);
        if (ratio(colour, ground) >= wanted)
            return colour;
    }
    return end;
}

/// Text that stands back: facts, explanations, headings. Panero's palette has it as the
/// placeholder text; another one (the system's look) often a half transparent colour.
inline QColor quiet(const QPalette &palette)
{
    const QColor window = palette.color(QPalette::Active, QPalette::Window);
    const QColor own = palette.color(QPalette::Active, QPalette::PlaceholderText);
    if (own.alpha() == 255 && ratio(own, window) >= Readable)
        return own;
    return readable(mix(palette.color(QPalette::Active, QPalette::WindowText), window, 0.6), window);
}

/// The edge of a box that is empty (a check box, a slider's knob).
inline QColor edge(const QPalette &palette)
{
    return readable(mix(palette.color(QPalette::Active, QPalette::Text), palette.color(QPalette::Active, QPalette::Base), 0.5),
                    palette.color(QPalette::Active, QPalette::Base), Visible);
}

/// The line icon @p symbol drawn in @p colour, for a row or a button filled with the accent
/// colour. A picture in colours stays as it is: its outline alone would say nothing.
inline QPixmap inked(const QPixmap &symbol, const QColor &colour)
{
    QImage image = symbol.toImage().convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QColor own = QColor::fromRgb(line[x]);
            if (qAlpha(line[x]) > 60 && own.saturation() > 90 && own.value() > 90)
                return symbol;
            line[x] = qRgba(colour.red(), colour.green(), colour.blue(), qAlpha(line[x]));
        }
    }
    QPixmap result = QPixmap::fromImage(image);
    result.setDevicePixelRatio(symbol.devicePixelRatio());
    return result;
}
}

#endif // PANEROCOLOURS_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCONVERT_H
#define PANEROCONVERT_H

#include <QByteArray>
#include <QDateTime>
#include <QSize>
#include <QString>

/**
 * The rules for a photo written in another format or size (TOOLS-SPEC §4.2):
 * the format, the size and the name each photo gets. Pure functions
 * (unit-tested). Written for Convert & Resize, which the owner took out again
 * (D-065); Send by E-mail (Phase 30) makes photos smaller with them.
 */
namespace PaneroConvert
{
enum class Format {
    Original, ///< the photo's own where Panero writes it (JPEG, PNG, TIFF, WebP), else JPEG
    Jpeg,
    Png,
    Webp,
};
enum class Size {
    Original,
    Email, ///< long edge 1600 px
    Web, ///< long edge 2048 px
    Custom,
};

struct Settings {
    Format format = Format::Original;
    Size size = Size::Original;
    /// Custom: the long edge in pixels, or a percentage with @c percent.
    int custom = 2000;
    bool percent = false;
    int quality = 90; ///< JPEG and WebP
    bool removeLocation = false;
    /// Multi-Rename's name pattern: [N] the name, [C] a number, [d] the date taken …
    QString names = QStringLiteral("[N]");

    QString toString() const; ///< for the settings
    static Settings fromString(const QString &text); ///< tolerant of missing keys
};

/// The long edge of E-mail and Web.
int presetEdge(Size size);
/// Whether this Qt writes @p format (WebP needs its image plugin).
bool canWrite(Format format);
/// The format @p path is written in.
QByteArray outputFormat(const Settings &settings, const QString &path);
/// "jpg", "png", "tif", "webp"
QString suffixFor(const QByteArray &format);
/// The written size of a photo of @p size: never larger than it was.
QSize outputSize(const Settings &settings, const QSize &size);
/// The new file name (no folder) of @p path, the @p number-th (from 1) of
/// @p count photos; @p taken its date taken (invalid: @p modified is used).
QString outputName(const Settings &settings, const QString &path, int number, int count, const QDateTime &taken,
                   const QDateTime &modified);
/// Whether the names use the date taken (read from the photos first).
bool namesUseDateTaken(const Settings &settings);
/// What is wrong with the names pattern ("" when nothing): empty, or a
/// character a file name cannot have.
QString namesProblem(const Settings &settings);
}

#endif // PANEROCONVERT_H

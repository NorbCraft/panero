/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROWHATSNEWNOTES_H
#define PANEROWHATSNEWNOTES_H

#include <QString>
#include <QVector>

/**
 * What's New (D-024): the parts without a window - version order, the
 * sections of the notes file (one "## <version>" heading per release) and
 * when the notes are shown after a start.
 */
namespace PaneroWhatsNewNotes
{
/// "0.1.1 (gitrev: abc)" -> "0.1.1", "v0.2.0" -> "0.2.0"
QString normalizedVersion(const QString &version);

/**
 * Compare two versions like strcmp (<0, 0, >0). Dot-separated parts compare
 * as numbers; a pre-release ("0.1.0-preview.13", "0.2.0~beta1") comes before
 * its release ("0.1.0"). Build metadata after '+' is ignored.
 */
int compareVersions(const QString &a, const QString &b);

struct Section {
    QString version; ///< first word of the heading ("0.1.1")
    QString title;   ///< the heading without "## "
    QString body;    ///< the Markdown below the heading
};

/// The "## <version>" sections of the notes, in file order (text before the first heading is skipped).
QVector<Section> parseSections(const QString &markdown);

/**
 * Show the notes after this start? Never for a new profile (the first-start
 * assistant runs instead), not when the version did not change or went back.
 * An empty lastSeen (a version before What's New existed) counts as older.
 */
bool shouldShowAfterStart(bool newProfile, const QString &lastSeen, const QString &current);

/// Sections newer than lastSeen, newest first; for an empty lastSeen only the newest section.
QVector<Section> sectionsSince(const QVector<Section> &sections, const QString &lastSeen);

/// All sections, newest first.
QVector<Section> newestFirst(QVector<Section> sections);

/// Markdown for the window: each section under "## Panero <title>".
QString toMarkdown(const QVector<Section> &sections);
}

#endif // PANEROWHATSNEWNOTES_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTOOLICONS_H
#define PANEROTOOLICONS_H

#include <QColor>
#include <QIcon>

#include <functional>

/**
 * The icons of the tools' headers, mode bars and floating controls (tool
 * kit, TOOLS-SPEC §1.3 K-1): one family, Panero Line (1.75 stroke, round
 * caps), whatever icon set the file manager uses. An icon follows the
 * window's light or dark colours as they are when it is painted.
 */
namespace PaneroToolIcons
{
/// The Panero Line icon @p name (a freedesktop name, as in
/// app/icons/panero-line/map.txt); the desktop's icon when it has none.
QIcon icon(const QString &name);
/// Mark (K-2): a thin circle with a tick; when on, filled with the mark
/// colour, as the marked photos' badges in the strip.
QIcon markIcon();
/// The colour of marks: red, as the file manager's marked rows (D-065); the
/// program gives the panel's mark colour (setMarkColorProvider).
QColor markColor();
void setMarkColorProvider(const std::function<QColor()> &provider);
}

#endif // PANEROTOOLICONS_H

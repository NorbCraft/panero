/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTOOLICONS_H
#define PANEROTOOLICONS_H

#include <QIcon>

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
/// Mark (K-2): a thin circle with a tick; when on, filled with the accent
/// colour, as the marked photos' badges in the strip.
QIcon markIcon();
}

#endif // PANEROTOOLICONS_H

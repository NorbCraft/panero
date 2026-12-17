/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QString>
#include <QStringList>

/**
 * Design mockup of Panero Text (Phase 31, TXT options page), on branch
 * mockup/txt only, never merged: Kate's editor component (katepart, loaded
 * as a KPart) in a window built from the tool kit, in the variants the
 * owner chooses between. `panero --mockup-text VARIANT FILE...`.
 */
namespace PaneroTextMockup
{
int run(const QString &variant, const QStringList &files);
}

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROLABEL_H
#define PANEROLABEL_H

#include <QString>

/// A name (of a file, folder, drive or program) as the text of a tab, button or menu entry:
/// there, a single "&" marks the letter of a shortcut and is not shown.
inline QString paneroLabel(QString name)
{
    return name.replace(QLatin1Char('&'), QLatin1String("&&"));
}

#endif // PANEROLABEL_H

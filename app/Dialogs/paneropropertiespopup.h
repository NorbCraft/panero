/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPROPERTIESPOPUP_H
#define PANEROPROPERTIESPOPUP_H

#include <functional>

#include <QString>

class KFileItem;
class QWidget;

/**
 * Properties of one item (D-059 P6): its name (to rename it), kind and size, where it
 * is, when it changed and was made, the program that opens it, what others may do with
 * it ("not open it / view it / change it") and Run as a program. "All Properties…" opens
 * KDE's dialog (owner, group, special permissions, checksums). Several items, and drives,
 * keep KDE's dialog.
 */
namespace PaneroPropertiesPopup
{
/// @p rename renames the item the panel's way (with Undo). Returns true when something
/// was changed.
bool ask(QWidget *parent, const KFileItem &item, const std::function<void(const QString &newName)> &rename);
}

#endif // PANEROPROPERTIESPOPUP_H

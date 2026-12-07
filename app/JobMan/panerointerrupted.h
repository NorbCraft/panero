/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROINTERRUPTED_H
#define PANEROINTERRUPTED_H

#include <QString>

class QWidget;
struct PaneroJournalEntry;

/**
 * The operations a crash or a forced stop interrupted (D-057 C1, TOOLS-SPEC §6), as
 * the operations journal found them at start: the words for the notice, and the
 * question for each, in Panero's pop-up:
 * - a copy or move: Continue (what is missing; files already there are skipped),
 *   Remove Partial Files, Keep as It Is;
 * - packing: Remove Partial Files (the incomplete archive), Keep as It Is;
 * - deleting and unpacking: Keep as It Is (continuing a deletion without its own
 *   question would not be safe; agent decision, logged).
 */
namespace PaneroInterrupted
{
/// "A copy to Documents was interrupted"
QString summary(const PaneroJournalEntry &entry);
/// The notice's text for everything pending ("2 operations were interrupted").
QString notice();
/// Asks about each pending operation, one after the other.
void resolve(QWidget *parent);
}

#endif // PANEROINTERRUPTED_H

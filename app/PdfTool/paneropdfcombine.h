/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFCOMBINE_H
#define PANEROPDFCOMBINE_H

#include <QStringList>

class PaneroToolHost;

/**
 * Combine into One PDF (TOOLS-SPEC §2.1, DOC-3; FM-1): the marked PDFs, in
 * the panel's order, become one new PDF. The files are opened on a worker
 * first (a protected or damaged one is named and nothing is written), then
 * the kit's Save popup asks for the name and the folder in Panero's window,
 * and qpdf writes the file through PaneroPdfNewFiles (checked, Activity,
 * one Undo step).
 */
namespace PaneroPdfCombine
{
/// Starts combining @p paths (local PDFs, two or more).
void combine(const QStringList &paths, PaneroToolHost *host);
/// A combine is running (the tool is not idle).
int running();
}

#endif // PANEROPDFCOMBINE_H

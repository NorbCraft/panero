/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFWINPRINT_H
#define PANEROPDFWINPRINT_H

#include "../Print/panerowinprinter.h"
#include "paneropdfprintjob.h"

#include <functional>

/// Prints a PDF in Windows, whose printers take no PDF (D-077 W8): each page is drawn in the
/// printer's resolution. The print page and what it prints are the same as with CUPS.
namespace PaneroPdfWinPrint
{
/// Paper, copies and sides of the print page into the printer's settings.
void apply(const PaneroPdfPrintJob::Options &options, PaneroWinPrinter::Settings *settings);

/// Run on a worker. @p settings may be empty: the printer's own. @p drawn is told how far it
/// is and may stop it by returning false. Empty when the printer has all pages, else why not.
QString print(const QString &path, const QByteArray &password, const PaneroPdfPrintJob::Options &options, PaneroWinPrinter::Settings settings,
              const std::function<bool(int done, int total)> &drawn);
}

#endif // PANEROPDFWINPRINT_H

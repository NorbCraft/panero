/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFPRINTJOB_H
#define PANEROPDFPRINTJOB_H

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

/**
 * Printing a PDF by sending the file itself to the printer (D-057 P2,
 * TOOLS-SPEC §2.1): the options of Panero PDF's Print mode turned into the
 * arguments of CUPS' `lp`. No widgets and no processes here, so it can be
 * tested on its own.
 */
namespace PaneroPdfPrintJob
{
/// Pages, 1-based and inclusive, in the order they were written.
using Ranges = QVector<QPair<int, int>>;

enum class Pages { All, Current, Range };
enum class Sides { One, LongEdge, ShortEdge };

struct Options {
    QString printer; ///< the CUPS queue; empty: the default printer
    QString title; ///< the job's name in the printer queue
    Pages pages = Pages::All;
    int currentPage = 1; ///< 1-based
    QString range; ///< as the user wrote it: "1-3, 5, 8-"
    int pageCount = 0;
    int copies = 1;
    Sides sides = Sides::One;
    bool fitToPaper = true; ///< false: actual size
    QString paper; ///< the printer's paper keyword (Windows: its number); empty: the printer's own
};

/**
 * Reads a page range such as "1-3, 5, 8-" ("8-": to the last page; "-4":
 * from the first). Spaces are ignored and ";" separates as "," does.
 * Returns the ranges in rising order, each page once (CUPS takes no others), or none
 * with @p error set.
 */
Ranges parseRange(const QString &text, int pageCount, QString *error = nullptr);

/// The pages @p options print, as ranges; empty if the range is not valid.
Ranges chosenPages(const Options &options, QString *error = nullptr);

/// The number of pages in @p ranges.
int countPages(const Ranges &ranges);

/// "1-3,5,8-20" for lp's -P.
QString pageList(const Ranges &ranges);

/// The sheets of paper: pages × copies, halved (rounded up per copy) for two sides.
int sheets(const Options &options, int pages);

/// lp's arguments for printing @p file with @p options (the file last, after "--").
QStringList lpArguments(const Options &options, const QString &file);

/// The request id in lp's answer ("request id is Office-42 (1 file(s))"), or an empty string.
QString requestId(const QString &lpOutput);
}

#endif // PANEROPDFPRINTJOB_H

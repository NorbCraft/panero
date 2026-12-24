/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPRINTJOB_H
#define PANEROPRINTJOB_H

#include "paneroprintrender.h"

#include <QPair>
#include <QStringList>
#include <QVector>

class QPrinter;

/**
 * Photos to a CUPS printer: the sheets are written into a PDF, which `lp` hands over,
 * as Panero PDF prints. lp says whether the printer took them; Qt's own printing says
 * nothing when it did not (review 6-3). What was chosen in the print dialog goes along.
 */
namespace PaneroPrintJob
{
struct Job {
    QString printer;
    QString title;
    QString media; ///< the paper's name for CUPS: "A4", "4x6.Borderless"
    int copies = 1;
    bool collate = true;
    QString sides; ///< "one-sided", "two-sided-long-edge", "two-sided-short-edge"
    bool grey = false;
    QVector<QPair<QString, QString>> options; ///< the driver's: quality, paper type …
};

/// What is set on @p printer after its dialog.
Job jobOf(const QPrinter &printer, const QString &title);
/// lp's arguments for @p job with @p file.
QStringList lpArguments(const Job &job, const QString &file);
/// Writes the sheets and hands them to lp; run on a worker. Empty when the printer system
/// took them, else why not. @p progress can stop it all the time.
QString send(const PaneroPrintLayout &layout, const Job &job, const PaneroPrintRender::Progress &progress);
}

#endif // PANEROPRINTJOB_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroprintjob.h"

#include "../ToolKit/panerolp.h"

#include <KLocalizedString>

#include <QDir>
#include <QPrintEngine>
#include <QPrinter>
#include <QProcess>
#include <QTemporaryDir>
#ifdef Q_OS_WIN
#include <QTransform>
#include <algorithm>
#endif

namespace
{
/// "name=value" as cupsParseOptions reads it.
QString option(const QString &name, QString value)
{
    bool plain = true;
    for (const QChar c : qAsConst(value))
        plain = plain && !c.isSpace() && c != QLatin1Char('"') && c != QLatin1Char('\'') && c != QLatin1Char('\\') && c != QLatin1Char('{');
    if (!plain) {
        value.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('"'), QLatin1String("\\\""));
        value = QLatin1Char('"') + value + QLatin1Char('"');
    }
    return name + QLatin1Char('=') + value;
}
}

namespace PaneroPrintJob
{
Job jobOf(const QPrinter &printer, const QString &title)
{
    Job job;
    job.printer = printer.printerName();
    job.title = title;
    job.media = printer.pageLayout().pageSize().key();
    job.copies = qMax(1, printer.copyCount());
    job.collate = printer.collateCopies();
    job.grey = printer.colorMode() == QPrinter::GrayScale;
    switch (printer.duplex()) {
    case QPrinter::DuplexNone:
        job.sides = QStringLiteral("one-sided");
        break;
    case QPrinter::DuplexAuto: // (the page is upright)
    case QPrinter::DuplexLongSide:
        job.sides = QStringLiteral("two-sided-long-edge");
        break;
    case QPrinter::DuplexShortSide:
        job.sides = QStringLiteral("two-sided-short-edge");
        break;
    }
    // Qt's CUPS options (qcups_p.h, PPK_CupsOptions): name, value, name, value …
    if (printer.printEngine()) {
        const QStringList pairs = printer.printEngine()->property(QPrintEngine::PrintEnginePropertyKey(0xfe00)).toStringList();
        for (int i = 0; i + 1 < pairs.size(); i += 2)
            job.options.append(qMakePair(pairs.at(i), pairs.at(i + 1)));
    }
    return job;
}

QStringList lpArguments(const Job &job, const QString &file)
{
    QStringList arguments;
    if (!job.printer.isEmpty())
        arguments << QStringLiteral("-d") << job.printer;
    if (!job.title.isEmpty())
        arguments << QStringLiteral("-t") << job.title;
    if (job.copies > 1)
        arguments << QStringLiteral("-n") << QString::number(job.copies) << QStringLiteral("-o")
                  << option(QStringLiteral("collate"), job.collate ? QStringLiteral("true") : QStringLiteral("false"));
    if (!job.media.isEmpty())
        arguments << QStringLiteral("-o") << option(QStringLiteral("media"), job.media);
    if (!job.sides.isEmpty())
        arguments << QStringLiteral("-o") << option(QStringLiteral("sides"), job.sides);
    // last, as in Qt's own printing: the dialog's choice for this printer wins
    for (const auto &entry : job.options)
        arguments << QStringLiteral("-o") << option(entry.first, entry.second);
    return arguments << QStringLiteral("--") << file;
}

#ifdef Q_OS_WIN
QString send(const PaneroPrintLayout &layout, const Job &job, const PaneroPrintRender::Progress &progress)
{
    PaneroWinPrinter::Settings settings = job.settings;
    settings.setPaper(layout.paper.windowsId);
    PaneroWinPrinter::Job out(settings, job.title, layout.sheets);
    if (!out.error().isEmpty())
        return out.error();
    // Photos have 300 ppi at most (PaneroPrintLayout::outputPpi): a little more than that is kept
    const double ppi = out.dpi(400);
    const QSizeF sheet(std::min(layout.paper.mm.width(), layout.paper.mm.height()), std::max(layout.paper.mm.width(), layout.paper.mm.height()));
    const bool lies = out.paperMm().width() > out.paperMm().height(); // the paper goes in with its long side first
    bool started = false;
    for (int round = 0; round < out.repeats(); ++round) {
        const QString error = PaneroPrintRender::eachSheet(layout, ppi, true, progress, [&out, &started, sheet, lies](int, const QImage &picture) {
            // (a photo that cannot be read is said before the printer starts)
            if (!started && !out.start())
                return out.error();
            started = true;
            if (!out.startPage())
                return out.error();
            out.draw(lies ? picture.transformed(QTransform().rotate(90)) : picture, QRectF(QPointF(), lies ? sheet.transposed() : sheet));
            return out.endPage() ? QString() : out.error();
        });
        if (!error.isEmpty())
            return error;
    }
    return out.finish() ? QString() : out.error();
}
#else
QString send(const PaneroPrintLayout &layout, const Job &job, const PaneroPrintRender::Progress &progress)
{
    const QString lp = PaneroLp::program();
    if (lp.isEmpty())
        return PaneroLp::missing();
    QTemporaryDir folder(QDir::tempPath() + QStringLiteral("/panero-print-XXXXXX")); // the user's only
    if (!folder.isValid())
        return i18n("Could not make a temporary folder for printing.");
    const QString file = folder.filePath(QStringLiteral("photos.pdf"));
    const QString error = PaneroPrintRender::writeForPrinter(layout, file, progress, job.title, job.grey);
    if (!error.isEmpty())
        return error;
    QProcess process;
    process.setProgram(lp);
    process.setArguments(lpArguments(job, file));
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();
    if (!process.waitForStarted(30000))
        return i18n("lp could not be started.");
    while (!process.waitForFinished(100) && process.state() != QProcess::NotRunning) {
        if (progress && !progress(layout.items.size(), layout.items.size())) {
            process.kill();
            process.waitForFinished(5000);
            return i18n("Cancelled.");
        }
    }
    const bool ended = process.exitStatus() == QProcess::NormalExit;
    if (ended && process.exitCode() == 0)
        return QString();
    return PaneroLp::refusal(ended ? process.exitCode() : -1, QString::fromLocal8Bit(process.readAllStandardError()));
}
#endif
}

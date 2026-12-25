/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfwinprint.h"

#include "paneropdfdocument.h"

#include <KLocalizedString>

#include <algorithm>
#include <cmath>

using namespace PaneroPdfPrintJob;

namespace
{
constexpr double mmPerInch = 25.4;
constexpr double pointsPerInch = 72;
// Letters are sharp with 600 dots per inch; more only makes the job larger. A page of
// a poster's size is drawn coarser instead of filling the memory.
constexpr double MostDpi = 600;
constexpr double MostPixels = 72e6;
}

namespace PaneroPdfWinPrint
{
void apply(const Options &options, PaneroWinPrinter::Settings *settings)
{
    using Set = PaneroWinPrinter::Settings::Sides;
    settings->setPaper(options.paper.toInt());
    settings->setSides(options.sides == Sides::LongEdge ? Set::LongEdge : options.sides == Sides::ShortEdge ? Set::ShortEdge : Set::One);
    settings->setCopies(options.copies);
}

QString print(const QString &path, const QByteArray &password, const Options &options, PaneroWinPrinter::Settings settings,
              const std::function<bool(int done, int total)> &drawn)
{
    PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
    const auto document = PaneroPdfDocument::open(path, password, &status);
    if (!document || status != PaneroPdfDocument::Status::Ok)
        return i18n("The PDF could not be opened for printing.");
    QString error;
    Options now = options;
    now.pageCount = document->pageCount();
    const Ranges ranges = chosenPages(now, &error);
    if (ranges.isEmpty())
        return error;
    const int pages = countPages(ranges);

    if (settings.isEmpty())
        settings = PaneroWinPrinter::Settings::of(options.printer);
    apply(options, &settings);
    PaneroWinPrinter::Job job(settings, options.title, pages);
    if (!job.error().isEmpty())
        return job.error();
    const QSizeF paper = job.paperMm();
    const QRectF reached = job.printableMm();
    const int total = pages * job.repeats();
    int done = 0;
    if (!job.start())
        return job.error();
    for (int round = 0; round < job.repeats(); ++round) {
        for (const auto &range : ranges) {
            for (int number = range.first; number <= range.second; ++number) {
                if (!drawn(done, total))
                    return i18n("Cancelled.");
                const QSizeF points = document->pageSize(number - 1);
                QSizeF mm = points * (mmPerInch / pointsPerInch);
                // A page that lies goes upright onto the paper, turned a quarter clockwise (D-058 L1)
                const bool turn = (mm.width() > mm.height()) != (paper.width() > paper.height());
                if (turn)
                    mm.transpose();
                const double scale = options.fitToPaper && !mm.isEmpty() ? std::min(reached.width() / mm.width(), reached.height() / mm.height()) : 1;
                const QSizeF size = mm * scale;
                double dpi = job.dpi(MostDpi);
                const double pixels = size.width() * size.height() / (mmPerInch * mmPerInch) * dpi * dpi;
                if (pixels > MostPixels)
                    dpi *= std::sqrt(MostPixels / pixels);
                const QImage image = document->render(number - 1, dpi * scale, turn ? 1 : 0);
                if (image.isNull())
                    return i18n("Page %1 could not be drawn.", number);
                // in the middle: of what the printer reaches when it is fitted to it, else of the paper
                const QPointF middle = options.fitToPaper ? reached.center() : QPointF(paper.width() / 2, paper.height() / 2);
                if (!job.startPage())
                    return job.error();
                job.draw(image, QRectF(middle.x() - size.width() / 2, middle.y() - size.height() / 2, size.width(), size.height()));
                if (!job.endPage())
                    return job.error();
                ++done;
            }
        }
    }
    drawn(done, total);
    return job.finish() ? QString() : job.error();
}
}

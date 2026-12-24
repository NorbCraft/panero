/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfprintjob.h"

#include <KLocalizedString>

#include <QRegularExpression>

#include <algorithm>

namespace PaneroPdfPrintJob
{
namespace
{
bool readNumber(const QString &text, int *value)
{
    bool ok = false;
    const int number = text.toInt(&ok);
    if (!ok || number < 1)
        return false;
    *value = number;
    return true;
}
}

Ranges parseRange(const QString &text, int pageCount, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return Ranges();
    };
    QString compact = text;
    compact.remove(QRegularExpression(QStringLiteral("\\s")));
    compact.replace(QLatin1Char(';'), QLatin1Char(','));
    // "–" and "—" as people type them in documents.
    compact.replace(QChar(0x2013), QLatin1Char('-'));
    compact.replace(QChar(0x2014), QLatin1Char('-'));
    if (compact.isEmpty())
        return fail(i18n("Write the pages to print, for example 1-3, 5."));
    Ranges ranges;
    const QStringList parts = compact.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const int dash = part.indexOf(QLatin1Char('-'));
        int first = 0;
        int last = 0;
        if (dash < 0) {
            if (!readNumber(part, &first))
                return fail(i18n("“%1” is not a page number.", part));
            last = first;
        } else {
            const QString from = part.left(dash);
            const QString to = part.mid(dash + 1);
            if (to.contains(QLatin1Char('-')) || (from.isEmpty() && to.isEmpty()))
                return fail(i18n("“%1” is not a range of pages.", part));
            if (from.isEmpty())
                first = 1;
            else if (!readNumber(from, &first))
                return fail(i18n("“%1” is not a range of pages.", part));
            if (to.isEmpty())
                last = pageCount;
            else if (!readNumber(to, &last))
                return fail(i18n("“%1” is not a range of pages.", part));
        }
        if (first > pageCount || last > pageCount)
            return fail(i18np("This PDF has 1 page.", "This PDF has %1 pages.", pageCount));
        if (first > last)
            return fail(i18n("“%1” goes backwards; write the lower page first.", part));
        ranges.append(qMakePair(first, last));
    }
    if (ranges.isEmpty())
        return fail(i18n("Write the pages to print, for example 1-3, 5."));
    // CUPS takes only rising pages, each once: "5, 1-3" and "3, 3" are 1-3,5 and 3 (review 6-12)
    std::sort(ranges.begin(), ranges.end());
    Ranges joined;
    for (const auto &range : qAsConst(ranges)) {
        if (!joined.isEmpty() && range.first <= joined.last().second)
            joined.last().second = qMax(joined.last().second, range.second);
        else
            joined.append(range);
    }
    if (error)
        error->clear();
    return joined;
}

Ranges chosenPages(const Options &options, QString *error)
{
    if (error)
        error->clear();
    if (options.pageCount < 1)
        return Ranges();
    switch (options.pages) {
    case Pages::All:
        return Ranges{qMakePair(1, options.pageCount)};
    case Pages::Current: {
        const int page = qBound(1, options.currentPage, options.pageCount);
        return Ranges{qMakePair(page, page)};
    }
    case Pages::Range:
        return parseRange(options.range, options.pageCount, error);
    }
    return Ranges();
}

int countPages(const Ranges &ranges)
{
    int count = 0;
    for (const auto &range : ranges)
        count += range.second - range.first + 1;
    return count;
}

QString pageList(const Ranges &ranges)
{
    QStringList parts;
    for (const auto &range : ranges)
        parts << (range.first == range.second ? QString::number(range.first) : QStringLiteral("%1-%2").arg(range.first).arg(range.second));
    return parts.join(QLatin1Char(','));
}

int sheets(const Options &options, int pages)
{
    const int perCopy = options.sides == Sides::One ? pages : (pages + 1) / 2;
    return perCopy * qMax(1, options.copies);
}

QStringList lpArguments(const Options &options, const QString &file)
{
    QStringList args;
    if (!options.printer.isEmpty())
        args << QStringLiteral("-d") << options.printer;
    if (!options.title.isEmpty())
        args << QStringLiteral("-t") << options.title;
    const int copies = qMax(1, options.copies);
    args << QStringLiteral("-n") << QString::number(copies);
    const Ranges ranges = chosenPages(options);
    if (copies > 1 && countPages(ranges) > 1)
        args << QStringLiteral("-o") << QStringLiteral("collate=true");
    if (options.pages != Pages::All && !ranges.isEmpty())
        args << QStringLiteral("-P") << pageList(ranges);
    switch (options.sides) {
    case Sides::One:
        args << QStringLiteral("-o") << QStringLiteral("sides=one-sided");
        break;
    case Sides::LongEdge:
        args << QStringLiteral("-o") << QStringLiteral("sides=two-sided-long-edge");
        break;
    case Sides::ShortEdge:
        args << QStringLiteral("-o") << QStringLiteral("sides=two-sided-short-edge");
        break;
    }
    if (!options.paper.isEmpty())
        args << QStringLiteral("-o") << QStringLiteral("media=%1").arg(options.paper);
    // print-scaling is the IPP name (CUPS 2.2 and later); fit-to-page the
    // older cups-filters one. Both are passed so either kind of queue obeys.
    if (options.fitToPaper)
        args << QStringLiteral("-o") << QStringLiteral("print-scaling=fit") << QStringLiteral("-o") << QStringLiteral("fit-to-page");
    else
        args << QStringLiteral("-o") << QStringLiteral("print-scaling=none");
    args << QStringLiteral("--") << file;
    return args;
}

QString requestId(const QString &lpOutput)
{
    static const QRegularExpression pattern(QStringLiteral("request id is (\\S+)"));
    const QRegularExpressionMatch match = pattern.match(lpOutput);
    return match.hasMatch() ? match.captured(1) : QString();
}
}

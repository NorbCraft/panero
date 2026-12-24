/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/PdfTool/paneropdfprintjob.h"

#include <QTest>

using namespace PaneroPdfPrintJob;

class PaneroPdfPrintJobTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parsesRanges_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("list");
        QTest::newRow("one page") << "5" << "5";
        QTest::newRow("range") << "1-3" << "1-3";
        QTest::newRow("several") << "1-3, 5, 8-10" << "1-3,5,8-10";
        QTest::newRow("to the end") << "18-" << "18-20";
        QTest::newRow("from the start") << "-2" << "1-2";
        QTest::newRow("spaces and semicolons") << " 2 - 4 ; 6 " << "2-4,6";
        QTest::newRow("en dash") << QStringLiteral("3–5") << "3-5";
        QTest::newRow("same page as range") << "7-7" << "7";
        QTest::newRow("trailing comma") << "1,2," << "1,2";
        // CUPS refuses pages that fall back or stand twice (6-12)
        QTest::newRow("not in order") << "5, 1-3" << "1-3,5";
        QTest::newRow("a page twice") << "3,3" << "3";
        QTest::newRow("ranges that overlap") << "4-8, 1-5, 7" << "1-8";
    }
    void parsesRanges()
    {
        QFETCH(QString, text);
        QFETCH(QString, list);
        QString error;
        const Ranges ranges = parseRange(text, 20, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(pageList(ranges), list);
    }

    void refusesBadRanges_data()
    {
        QTest::addColumn<QString>("text");
        QTest::newRow("empty") << "";
        QTest::newRow("only spaces") << "   ";
        QTest::newRow("word") << "first";
        QTest::newRow("zero") << "0";
        QTest::newRow("past the end") << "21";
        QTest::newRow("range past the end") << "15-25";
        QTest::newRow("backwards") << "5-3";
        QTest::newRow("double dash") << "1-2-3";
        QTest::newRow("dash only") << "-";
        QTest::newRow("negative") << "--3";
    }
    void refusesBadRanges()
    {
        QFETCH(QString, text);
        QString error;
        QVERIFY(parseRange(text, 20, &error).isEmpty());
        QVERIFY(!error.isEmpty());
    }

    void countsPagesAndSheets()
    {
        Options options;
        options.pageCount = 20;
        options.pages = Pages::Range;
        options.range = QStringLiteral("1-3, 5");
        const Ranges ranges = chosenPages(options);
        QCOMPARE(countPages(ranges), 4);
        QCOMPARE(sheets(options, 4), 4);
        options.copies = 2;
        QCOMPARE(sheets(options, 4), 8);
        options.sides = Sides::LongEdge;
        QCOMPARE(sheets(options, 4), 4);
        QCOMPARE(sheets(options, 5), 6); // each copy starts on a new sheet
        options.pages = Pages::Current;
        options.currentPage = 99;
        QCOMPARE(pageList(chosenPages(options)), QStringLiteral("20"));
    }

    void buildsLpArguments()
    {
        Options options;
        options.printer = QStringLiteral("Office");
        options.title = QStringLiteral("Report.pdf");
        options.pageCount = 20;
        options.pages = Pages::Range;
        options.range = QStringLiteral("1-3,5");
        options.copies = 2;
        options.sides = Sides::LongEdge;
        options.fitToPaper = false;
        options.paper = QStringLiteral("A4");
        const QStringList args = lpArguments(options, QStringLiteral("/tmp/-odd name.pdf"));
        QCOMPARE(args,
                 QStringList({"-d", "Office", "-t", "Report.pdf", "-n", "2", "-o", "collate=true", "-P", "1-3,5", "-o", "sides=two-sided-long-edge", "-o",
                              "media=A4", "-o", "print-scaling=none", "--", "/tmp/-odd name.pdf"}));
    }

    void buildsLpArgumentsForAllPages()
    {
        Options options;
        options.pageCount = 1;
        const QStringList args = lpArguments(options, QStringLiteral("a.pdf"));
        // the default printer, no page list, one copy without collating, fit to the paper
        QCOMPARE(args, QStringList({"-n", "1", "-o", "sides=one-sided", "-o", "print-scaling=fit", "-o", "fit-to-page", "--", "a.pdf"}));
    }

    void readsRequestId()
    {
        QCOMPARE(requestId(QStringLiteral("request id is Office-42 (1 file(s))\n")), QStringLiteral("Office-42"));
        QCOMPARE(requestId(QStringLiteral("lp: Error - The printer or class does not exist.")), QString());
    }
};

QTEST_GUILESS_MAIN(PaneroPdfPrintJobTest)

#include "paneropdfprintjobtest.moc"

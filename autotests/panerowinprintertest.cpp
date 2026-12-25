/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/PdfTool/paneropdfdocument.h"
#include "../app/PdfTool/paneropdfwinprint.h"
#include "../app/Print/panerowinprinter.h"

#include <KLocalizedString>

#include <QElapsedTimer>
#include <QFileInfo>
#include <QPainter>
#include <QPdfWriter>
#include <QPrinterInfo>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

/// Printing in Windows (D-077 W8). "Microsoft Print to PDF" is a printer that every Windows has,
/// and what it printed can be looked at; without it (Wine) only what fails is tested.
class PaneroWinPrinterTest : public QObject
{
    Q_OBJECT

    QString m_printer;

    /// The box of the pixels of @p colour, in mm on a page that was drawn with 254 dpi.
    static QRectF boxOf(const QImage &page, const QColor &colour)
    {
        QRect box;
        for (int y = 0; y < page.height(); ++y) {
            for (int x = 0; x < page.width(); ++x) {
                const QColor c = page.pixelColor(x, y);
                if (qAbs(c.red() - colour.red()) < 60 && qAbs(c.green() - colour.green()) < 60 && qAbs(c.blue() - colour.blue()) < 60)
                    box |= QRect(x, y, 1, 1);
            }
        }
        return QRectF(box.x() / 10.0, box.y() / 10.0, box.width() / 10.0, box.height() / 10.0);
    }

    static bool about(const QRectF &box, const QRectF &wanted)
    {
        const bool same = qAbs(box.x() - wanted.x()) < 0.6 && qAbs(box.y() - wanted.y()) < 0.6 && qAbs(box.width() - wanted.width()) < 0.6
            && qAbs(box.height() - wanted.height()) < 0.6;
        if (!same)
            qWarning() << "there" << box << "wanted" << wanted;
        return same;
    }

    /// The printer writes its file after it was told everything.
    static std::shared_ptr<PaneroPdfDocument> printed(const QString &file)
    {
        QElapsedTimer waited;
        waited.start();
        qint64 before = -1;
        while (waited.elapsed() < 60000) {
            const qint64 size = QFileInfo(file).size();
            if (size > 0 && size == before) {
                PaneroPdfDocument::Status status;
                const auto document = PaneroPdfDocument::open(file, QByteArray(), &status);
                if (document && status == PaneroPdfDocument::Status::Ok)
                    return document;
            }
            before = size;
            QTest::qWait(300);
        }
        return nullptr;
    }

private Q_SLOTS:
    void initTestCase()
    {
        KLocalizedString::setApplicationDomain("panero");
        const QStringList names = QPrinterInfo::availablePrinterNames();
        qInfo() << "printers:" << names;
        for (const QString &name : names) {
            if (name.contains(QLatin1String("Print to PDF")))
                m_printer = name;
        }
    }
    void cleanup() { qunsetenv("PANERO_PRINT_TEST_FILE"); }

    void aPrinterThatIsNotThere()
    {
        const QString name = QStringLiteral("No such printer");
        QVERIFY(PaneroWinPrinter::read(name, true).papers.isEmpty());
        const auto settings = PaneroWinPrinter::Settings::of(name);
        QVERIFY(settings.isEmpty());
        PaneroWinPrinter::Job job(settings, QStringLiteral("x"), 1);
        QVERIFY(!job.error().isEmpty());
        QVERIFY(!job.start());
    }

    void readsPapersAndSettings()
    {
        if (m_printer.isEmpty())
            QSKIP("There is no printer that writes a PDF");
        const auto printer = PaneroWinPrinter::read(m_printer, true);
        bool a4 = false;
        for (const auto &paper : printer.papers) {
            if (paper.id == 9) {
                a4 = true;
                QVERIFY(qAbs(paper.mm.width() - 210) < 1 && qAbs(paper.mm.height() - 297) < 1);
            }
            QVERIFY(!paper.name.isEmpty());
        }
        QVERIFY(a4);
        auto settings = PaneroWinPrinter::Settings::of(m_printer);
        QVERIFY(!settings.isEmpty());
        settings.setPaper(8); // A3
        QCOMPARE(settings.paper(), 8);
        settings.setPaper(9);
        QCOMPARE(settings.paper(), 9);
        settings.setCopies(3);
        QCOMPARE(settings.copies(), 3);
        const PaneroWinPrinter::Job job(settings, QString(), 2);
        QVERIFY(qAbs(job.paperMm().width() - 210) < 1 && qAbs(job.paperMm().height() - 297) < 1);
        QVERIFY(job.dpi(400) > 199 && job.dpi(400) <= 400);
        const double times = job.dpi(1e6) / job.dpi(400);
        QVERIFY(qAbs(times - std::round(times)) < 1e-6); // a whole number of dots for each pixel
    }

    void drawsWhereItShould()
    {
        if (m_printer.isEmpty())
            QSKIP("There is no printer that writes a PDF");
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("drawn ä.pdf"));
        qputenv("PANERO_PRINT_TEST_FILE", file.toUtf8());
        auto settings = PaneroWinPrinter::Settings::of(m_printer);
        settings.setPaper(9);
        {
            PaneroWinPrinter::Job job(settings, QStringLiteral("Drawn"), 1);
            QVERIFY2(job.start(), qPrintable(job.error()));
            QVERIFY(job.startPage());
            // a page of white with a red and a black square
            QImage page(2100, 2970, QImage::Format_RGB32);
            page.fill(Qt::white);
            QPainter painter(&page);
            painter.fillRect(300, 400, 500, 600, Qt::red);
            painter.fillRect(1000, 2000, 700, 300, Qt::black);
            painter.end();
            job.draw(page, QRectF(0, 0, 210, 297));
            QVERIFY2(job.endPage(), qPrintable(job.error()));
            QVERIFY2(job.finish(), qPrintable(job.error()));
        }
        const auto document = printed(file);
        QVERIFY(document);
        QCOMPARE(document->pageCount(), 1);
        const QImage seen = document->render(0, 254);
        QVERIFY(about(boxOf(seen, Qt::red), QRectF(30, 40, 50, 60)));
        QVERIFY(about(boxOf(seen, Qt::black), QRectF(100, 200, 70, 30)));
    }

    /// The chosen pages, a lying one turned onto the upright paper, twice.
    void printsAPdf()
    {
        if (m_printer.isEmpty())
            QSKIP("There is no printer that writes a PDF");
        QTemporaryDir dir;
        const QString source = dir.filePath(QStringLiteral("source.pdf"));
        {
            QPdfWriter pdf(source);
            pdf.setResolution(254);
            pdf.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF()));
            QPainter painter(&pdf);
            painter.fillRect(100, 100, 200, 200, Qt::blue); // page 1: is not printed
            pdf.newPage();
            painter.fillRect(300, 400, 500, 600, Qt::red);
            pdf.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Landscape, QMarginsF()));
            pdf.newPage();
            painter.fillRect(300, 400, 500, 600, Qt::green);
        }
        const QString file = dir.filePath(QStringLiteral("printed.pdf"));
        qputenv("PANERO_PRINT_TEST_FILE", file.toUtf8());
        PaneroPdfPrintJob::Options options;
        options.printer = m_printer;
        options.title = QStringLiteral("source.pdf");
        options.pages = PaneroPdfPrintJob::Pages::Range;
        options.range = QStringLiteral("2-");
        options.copies = 2;
        options.fitToPaper = false;
        options.paper = QStringLiteral("9");
        int told = 0;
        const QString error = PaneroPdfWinPrint::print(source, QByteArray(), options, PaneroWinPrinter::Settings(), [&told](int, int) {
            ++told;
            return true;
        });
        QCOMPARE(error, QString());
        QVERIFY(told >= 3);
        const auto document = printed(file);
        QVERIFY(document);
        QVERIFY2(document->pageCount() == 4 || document->pageCount() == 2, qPrintable(QString::number(document->pageCount()))); // (2: the driver was to make the copies)
        QVERIFY(about(boxOf(document->render(0, 254), Qt::red), QRectF(30, 40, 50, 60)));
        // (x, y) of the lying page is at (210 - y - height, x) of the upright one
        const QImage turned = document->render(1, 254);
        QVERIFY(turned.height() > turned.width());
        QVERIFY(about(boxOf(turned, Qt::green), QRectF(210 - 40 - 60, 30, 60, 50)));
    }

    void stopsWhenAsked()
    {
        if (m_printer.isEmpty())
            QSKIP("There is no printer that writes a PDF");
        QTemporaryDir dir;
        const QString source = dir.filePath(QStringLiteral("source.pdf"));
        {
            QPdfWriter pdf(source);
            QPainter painter(&pdf);
            painter.fillRect(100, 100, 200, 200, Qt::blue);
            pdf.newPage();
            painter.fillRect(100, 100, 200, 200, Qt::blue);
        }
        qputenv("PANERO_PRINT_TEST_FILE", dir.filePath(QStringLiteral("stopped.pdf")).toUtf8());
        PaneroPdfPrintJob::Options options;
        options.printer = m_printer;
        const QString error = PaneroPdfWinPrint::print(source, QByteArray(), options, PaneroWinPrinter::Settings(), [](int done, int) { return done < 1; });
        QVERIFY(!error.isEmpty());
        QVERIFY(PaneroPdfWinPrint::print(dir.filePath(QStringLiteral("none.pdf")), QByteArray(), options, PaneroWinPrinter::Settings(), [](int, int) {
                    return true;
                }).size() > 0);
    }
};

QTEST_MAIN(PaneroWinPrinterTest)

#include "panerowinprintertest.moc"

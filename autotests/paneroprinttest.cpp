/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/Print/paneroprintjob.h"
#include "../app/Print/paneroprintlayout.h"
#include "../app/Print/paneroprintrender.h"

#include <KLocalizedString>

#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QPrinter>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>
#include <functional>

namespace
{
PaneroPrintPaper a4(double minimumMargin = 0, bool borderless = false)
{
    PaneroPrintPaper paper = PaneroPrintSizes::papers().first();
    paper.minimumMargins = QMarginsF(minimumMargin, minimumMargin, minimumMargin, minimumMargin);
    paper.borderless = borderless;
    return paper;
}

QString photo(const QTemporaryDir &dir, const QString &name, const QSize &size, const QColor &colour)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(colour);
    const QString path = dir.filePath(name);
    image.save(path, "PNG");
    return path;
}

/// One more photo that fills a page of its own.
void addPage(PaneroPrintLayout &layout, const QString &path, const QSize &size)
{
    const int id = layout.addItem(path, size, QStringLiteral("page"), QSizeF(100, 150));
    layout.item(id)->fit = true;
    layout.updatePageItems();
    layout.syncPlacements();
    layout.arrange();
}

/// Bounds of the pixels close to @p colour.
QRect bounds(const QImage &image, const QColor &colour)
{
    QRect box;
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QColor c(line[x]);
            if (qAbs(c.red() - colour.red()) < 40 && qAbs(c.green() - colour.green()) < 40 && qAbs(c.blue() - colour.blue()) < 40)
                box = box.united(QRect(x, y, 1, 1));
        }
    }
    return box;
}
}

class PaneroPrintTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        KLocalizedString::setApplicationDomain("panero");
    }

    void sizes()
    {
        QCOMPARE(PaneroPrintSizes::fileTag(QSizeF(100, 150)), QStringLiteral("10x15cm"));
        QCOMPARE(PaneroPrintSizes::fileTag(QSizeF(35, 45)), QStringLiteral("3.5x4.5cm"));
        // D-052: the lab sizes at their real (inch) dimensions and passport
        // (D-053: A4 is "Fill the paper", added by the panel).
        QStringList keys;
        for (const auto &size : PaneroPrintSizes::photoSizes()) {
            keys << size.key;
            if (size.key == QLatin1String("10x15"))
                QVERIFY(qAbs(size.mm.width() - 101.6) < 1e-9 && qAbs(size.mm.height() - 152.4) < 1e-9);
            if (size.key == QLatin1String("9x13"))
                QVERIFY(qAbs(size.mm.width() - 88.9) < 1e-9 && qAbs(size.mm.height() - 127) < 1e-9);
            if (size.key == QLatin1String("passport")) {
                QCOMPARE(size.mm, QSizeF(35, 45));
                QCOMPARE(size.label, QString::fromUtf8("3.5 × 4.5")); // D-054, not "Passport"
            }
            QVERIFY(!size.detail.isEmpty());
        }
        QCOMPARE(keys, QStringList({QStringLiteral("9x13"), QStringLiteral("10x15"), QStringLiteral("13x18"), QStringLiteral("15x20"),
                                    QStringLiteral("passport")}));
        QCOMPARE(PaneroPrintSizes::papers().first().mm, QSizeF(210, 297));
        // No margin or gap of Panero's own.
        const PaneroPrintLayout layout;
        QCOMPARE(layout.marginMm, 0.0);
        QCOMPARE(layout.spacingMm, 0.0);
    }

    void twoLabPrintsSideBySide()
    {
        // Two 10 × 15 (101.6 mm wide) need 203.2 mm; A4 minus the HP's 2.96 mm
        // edges leaves 204.08 mm: side by side without a gap (D-052 R6).
        PaneroPrintLayout layout;
        layout.paper = a4(2.96);
        const int id = layout.addItem(QStringLiteral("a.jpg"), QSize(4000, 6000), QStringLiteral("10x15"), QSizeF(101.6, 152.4));
        layout.item(id)->copies = 2;
        layout.syncPlacements();
        QCOMPARE(layout.placements.size(), 2);
        QCOMPARE(layout.sheets, 1);
        QVERIFY(layout.printable());
        // They touch: one cut between them.
        const QRectF a = layout.rectMm(layout.placements[0]), b = layout.rectMm(layout.placements[1]);
        const auto near = [](double x, double y) { return qAbs(x - y) < 0.01; };
        QVERIFY(near(a.right(), b.left()) || near(b.right(), a.left()) || near(a.bottom(), b.top()) || near(b.bottom(), a.top()));
        // A gap is kept when asked for.
        layout.spacingMm = 1;
        layout.arrange();
        QVERIFY(layout.printable());
        QVERIFY(!layout.rectMm(layout.placements[0]).adjusted(-0.99, -0.99, 0.99, 0.99).intersects(layout.rectMm(layout.placements[1])));
    }

    void cropAndResolution()
    {
        PaneroPrintItem item;
        item.pixels = QSize(6000, 4000);
        item.sizeMm = QSizeF(100, 150);
        item.landscape = true;
        // Same shape: the whole photo.
        QCOMPARE(item.frameMm(), QSizeF(150, 100));
        QCOMPARE(item.crop(), QRectF(0, 0, 1, 1));
        QVERIFY(qAbs(item.ppi() - 6000 / (150 / 25.4)) < 0.5);
        // Portrait frame on a landscape photo: a centred strip of 4/9.
        item.landscape = false;
        const QRectF c = item.crop();
        QVERIFY(qAbs(c.width() - 4.0 / 9) < 1e-9 && qAbs(c.height() - 1) < 1e-9);
        QVERIFY(qAbs(c.center().x() - 0.5) < 1e-9);
        // The user's frame (D-053 crop step) is kept when it has the shape.
        item.userCrop = QRectF(0, 0, 2.0 / 9, 0.5);
        QVERIFY(qAbs(item.crop().width() - 2.0 / 9) < 1e-9 && qAbs(item.crop().height() - 0.5) < 1e-9);
        QCOMPARE(item.crop().topLeft(), QPointF(0, 0));
        // Another size: the same centre and area in the new shape, on the photo.
        item.landscape = true;
        const QRectF moved = item.crop();
        QVERIFY(qAbs(moved.width() * 6000 / (moved.height() * 4000) - 1.5) < 1e-6);
        QVERIFY(QRectF(0, 0, 1, 1).adjusted(-1e-9, -1e-9, 1e-9, 1e-9).contains(moved));
        // Fit: the whole photo inside the frame, white bands top and bottom;
        // the user's frame there is free.
        item.userCrop = QRectF();
        item.fit = true;
        QCOMPARE(item.crop(), QRectF(0, 0, 1, 1));
        const QRectF area = item.imageRectMm();
        QVERIFY(qAbs(area.width() - 150) < 1e-9 && qAbs(area.height() - 100) < 1e-9);
        item.landscape = false;
        QVERIFY(qAbs(item.imageRectMm().width() - 100) < 1e-9 && qAbs(item.imageRectMm().height() - 100.0 / 1.5) < 1e-9);
        item.userCrop = QRectF(0.25, 0.25, 0.5, 0.25);
        QCOMPARE(item.crop(), QRectF(0.25, 0.25, 0.5, 0.25));
        // A quarter turn: the photo is upright, the portrait frame takes all of it.
        item.fit = false;
        item.userCrop = QRectF();
        item.turns = 1;
        QCOMPARE(item.orientedPixels(), QSize(4000, 6000));
        QCOMPARE(item.crop(), QRectF(0, 0, 1, 1));
        QCOMPARE(item.recipe().turns, 1);
        QVERIFY(qAbs(item.ppi() - 4000 / (100 / 25.4)) < 0.5);
    }

    void separatePhotos()
    {
        // Print… (D-053 S2): each photo on its own paper; copies of a small
        // size share one.
        PaneroPrintLayout layout;
        layout.paper = a4();
        layout.separatePhotos = true;
        const int a = layout.addItem(QStringLiteral("a.jpg"), QSize(3000, 2000), QStringLiteral("passport"), QSizeF(35, 45));
        const int b = layout.addItem(QStringLiteral("b.jpg"), QSize(3000, 2000), QStringLiteral("passport"), QSizeF(35, 45));
        layout.item(a)->copies = 4;
        layout.item(b)->copies = 2;
        layout.syncPlacements();
        QCOMPARE(layout.placements.size(), 6);
        QCOMPARE(layout.sheets, 2);
        for (const auto &p : layout.placements)
            QCOMPARE(p.sheet, p.item == a ? 0 : 1);
        QVERIFY(layout.printable());
        // Together on one sheet otherwise.
        layout.separatePhotos = false;
        layout.arrange();
        QCOMPARE(layout.sheets, 1);
    }

    void threeSizesOnA4()
    {
        // The owner's example: 5 × 5, 10 × 15 and 9 × 11 cm on one A4.
        PaneroPrintLayout layout;
        layout.paper = a4(3);
        layout.spacingMm = 3;
        layout.addItem(QStringLiteral("a.jpg"), QSize(3000, 3000), QStringLiteral("5x5"), QSizeF(50, 50));
        layout.addItem(QStringLiteral("b.jpg"), QSize(6000, 4000), QStringLiteral("10x15"), QSizeF(100, 150));
        layout.addItem(QStringLiteral("c.jpg"), QSize(3000, 4000), QStringLiteral("custom"), QSizeF(90, 110));
        layout.syncPlacements();
        QCOMPARE(layout.placements.size(), 3);
        QCOMPARE(layout.sheets, 1);
        QVERIFY(layout.printable());
        // Inside the printable area, with the spacing between them.
        for (int i = 0; i < 3; ++i)
            QVERIFY(layout.printableMm().adjusted(-0.01, -0.01, 0.01, 0.01).contains(layout.rectMm(layout.placements[i])));
        for (int i = 0; i < 3; ++i)
            for (int j = i + 1; j < 3; ++j)
                QVERIFY(!layout.rectMm(layout.placements[i]).adjusted(-2.9, -2.9, 2.9, 2.9).intersects(layout.rectMm(layout.placements[j])));
        // The frame of the 10 × 15 keeps its exact size (turned or not).
        for (const auto &p : layout.placements)
            if (p.item == 2) {
                const QSizeF s = layout.rectMm(p).size();
                QVERIFY(s == QSizeF(150, 100) || s == QSizeF(100, 150));
            }
    }

    void copiesMakeSheets()
    {
        PaneroPrintLayout layout;
        layout.paper = a4();
        layout.marginMm = 5;
        layout.spacingMm = 3;
        const int id = layout.addItem(QStringLiteral("b.jpg"), QSize(6000, 4000), QStringLiteral("10x15"), QSizeF(100, 150));
        layout.item(id)->copies = 4;
        layout.syncPlacements();
        QCOMPARE(layout.placements.size(), 4);
        // 200 × 287 mm hold two 10 × 15 cm photos with 3 mm between them.
        QCOMPARE(layout.sheets, 2);
        QVERIFY(layout.printable());
        // Smaller margins and spacing: three per sheet.
        layout.marginMm = 3;
        layout.spacingMm = 2;
        layout.arrange();
        QCOMPARE(layout.sheets, 2);
        int onFirst = 0;
        for (const auto &p : layout.placements)
            onFirst += p.sheet == 0;
        QCOMPARE(onFirst, 3);
    }

    void tooLargeAndBorderless()
    {
        PaneroPrintLayout layout;
        layout.paper = a4(3);
        layout.marginMm = 0;
        layout.addItem(QStringLiteral("b.jpg"), QSize(4000, 6000), QStringLiteral("a4"), QSizeF(210, 297));
        layout.syncPlacements();
        QVERIFY(layout.problems(0) & PaneroPrintLayout::TooLarge);
        QVERIFY(!layout.printable());
        // Nothing was made smaller.
        QCOMPARE(layout.rectMm(layout.placements[0]).size(), QSizeF(210, 297));
        // Make It Fit (asked by the user): the largest A4-shaped frame in
        // 204 × 291 mm, whole millimetres.
        PaneroPrintLayout shrunk = layout;
        QCOMPARE(shrunk.shrinkToFit(), 1);
        shrunk.arrange();
        QVERIFY(shrunk.printable());
        QCOMPARE(shrunk.items[0].sizeKey, QStringLiteral("custom"));
        QCOMPARE(shrunk.items[0].sizeMm, QSizeF(204, 288));
        layout.paper.borderless = true;
        layout.paper.minimumMargins = QMarginsF();
        layout.arrange();
        QVERIFY(layout.printable());
        QCOMPARE(layout.rectMm(layout.placements[0]), QRectF(0, 0, 210, 297));
        // A printer's 99.8 × 149.9 mm paper still takes a 10 × 15 cm photo.
        layout.paper.mm = QSizeF(99.8, 149.9);
        layout.item(1)->sizeKey = QStringLiteral("10x15");
        layout.item(1)->sizeMm = QSizeF(100, 150);
        layout.arrange();
        QVERIFY(layout.printable());
    }

    void movingAndConflicts()
    {
        PaneroPrintLayout layout;
        layout.paper = a4();
        layout.addItem(QStringLiteral("a.jpg"), QSize(3000, 3000), QStringLiteral("5x5"), QSizeF(50, 50));
        layout.addItem(QStringLiteral("b.jpg"), QSize(3000, 3000), QStringLiteral("5x5"), QSizeF(50, 50));
        layout.syncPlacements();
        QVERIFY(layout.printable());
        layout.move(1, layout.placements[0].topLeftMm + QPointF(10, 10), 0);
        QVERIFY(layout.manual);
        QVERIFY(layout.problems(1) & PaneroPrintLayout::Overlap);
        QVERIFY(!layout.printable());
        // Snapping: dropped 1 mm from the margin, it lands on the margin.
        layout.move(1, QPointF(6, 150), 2);
        QCOMPARE(layout.placements[1].topLeftMm.x(), 5.0);
        // A new copy goes to free space and keeps the others where they are.
        const QPointF kept = layout.placements[1].topLeftMm;
        layout.item(1)->copies = 2;
        layout.syncPlacements();
        QCOMPARE(layout.placements.size(), 3);
        QCOMPARE(layout.placements[1].topLeftMm, kept);
        layout.arrange();
        QVERIFY(!layout.manual);
        QVERIFY(layout.printable());
    }

    void lowResolution()
    {
        PaneroPrintLayout layout;
        layout.paper = a4();
        const int small = layout.addItem(QStringLiteral("a.jpg"), QSize(600, 400), QStringLiteral("10x15"), QSizeF(100, 150));
        layout.addItem(QStringLiteral("b.jpg"), QSize(6000, 4000), QStringLiteral("10x15"), QSizeF(100, 150));
        QCOMPARE(layout.lowResolution(), QVector<int>{small});
        QVERIFY(layout.item(small)->ppi() < PaneroPrintLayout::blurryPpi + 5);
    }

    void exactSizeOnTheSheet()
    {
        QTemporaryDir dir;
        PaneroPrintLayout layout;
        layout.paper = a4();
        layout.cutGuides = false;
        const QString path = photo(dir, QStringLiteral("red.png"), QSize(3000, 2000), Qt::red);
        layout.addItem(path, QSize(3000, 2000), QStringLiteral("10x15"), QSizeF(100, 150));
        layout.syncPlacements();
        QString error;
        const auto images = PaneroPrintRender::prepare(layout, nullptr, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        // 10 dots per mm: the photo must cover 1500 × 1000 dots.
        QImage sheet(2100, 2970, QImage::Format_RGB32);
        sheet.fill(Qt::white);
        QPainter painter(&sheet);
        painter.scale(10, 10);
        PaneroPrintRender::paintSheet(painter, layout, 0, images);
        painter.end();
        const QRect box = bounds(sheet, Qt::red);
        const QSize expected = layout.placements[0].turned ? QSize(1000, 1500) : QSize(1500, 1000);
        QVERIFY2(qAbs(box.width() - expected.width()) <= 1 && qAbs(box.height() - expected.height()) <= 1,
                 qPrintable(QStringLiteral("%1x%2").arg(box.width()).arg(box.height())));
    }

    /// The owner's calibration chain (dev/PRINT-PLAN.md §11): a 5 × 6 cm
    /// photo on a 10 × 15 sheet saved as JPEG; that JPEG printed at 10 × 15
    /// on A4 still shows the photo at 5 × 6 cm.
    void calibrationChain()
    {
        QTemporaryDir dir;
        const QString green = photo(dir, QStringLiteral("green.png"), QSize(600, 720), Qt::green);
        PaneroPrintLayout sheet;
        for (const auto &paper : PaneroPrintSizes::papers())
            if (paper.key == QLatin1String("4x6"))
                sheet.paper = paper;
        sheet.cutGuides = false;
        sheet.addItem(green, QSize(600, 720), QStringLiteral("custom"), QSizeF(50, 60));
        sheet.syncPlacements();
        sheet.arrange();
        QVERIFY(sheet.printable());
        QStringList written;
        QCOMPARE(PaneroPrintRender::writeImages(sheet, {dir.filePath(QStringLiteral("sheet.jpg"))}, true, false, nullptr, &written), QString());
        const QImage jpeg(written.first());
        // A lab's 10 × 15: 4 × 6 in at 300 ppi, exactly 2:3.
        QCOMPARE(jpeg.size(), sheet.landscapePaper ? QSize(1800, 1200) : QSize(1200, 1800));
        QVERIFY(qAbs(jpeg.dotsPerMeterX() - 11811) <= 2);
        // 50 × 60 mm at 300 ppi: 590.6 × 708.7 pixels.
        const QRect onSheet = bounds(jpeg, Qt::green);
        const QSize sheetBox = sheet.placements[0].turned ? QSize(709, 591) : QSize(591, 709);
        QVERIFY2(qAbs(onSheet.width() - sheetBox.width()) <= 2 && qAbs(onSheet.height() - sheetBox.height()) <= 2,
                 qPrintable(QStringLiteral("%1x%2").arg(onSheet.width()).arg(onSheet.height())));

        // The sheet JPEG printed at 10 × 15 on A4, painted at 10 dots per mm.
        PaneroPrintLayout a4Print;
        a4Print.paper = a4();
        a4Print.cutGuides = false;
        a4Print.addItem(written.first(), jpeg.size(), QStringLiteral("10x15"), QSizeF(101.6, 152.4));
        a4Print.syncPlacements();
        QString error;
        const auto images = PaneroPrintRender::prepare(a4Print, nullptr, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QImage page(2100, 2970, QImage::Format_RGB32);
        page.fill(Qt::white);
        QPainter painter(&page);
        painter.scale(10, 10);
        PaneroPrintRender::paintSheet(painter, a4Print, 0, images);
        painter.end();
        const QRect onPage = bounds(page, Qt::green);
        const bool across = onSheet.width() > onSheet.height();
        const bool turned = a4Print.placements[0].turned;
        const QSize pageBox = (across != turned) ? QSize(600, 500) : QSize(500, 600);
        QVERIFY2(qAbs(onPage.width() - pageBox.width()) <= 3 && qAbs(onPage.height() - pageBox.height()) <= 3,
                 qPrintable(QStringLiteral("%1x%2").arg(onPage.width()).arg(onPage.height())));
    }

    /// D-058 E1: printers keep 6 mm free at the right and bottom; borderless
    /// papers none.
    void printerEdge()
    {
        const QPageSize a4(QPageSize::A4);
        const PaneroPrintPaper paper = PaneroPrintSizes::paperFor(a4, QMarginsF(2.96, 2.96, 2.96, 2.96));
        QCOMPARE(paper.minimumMargins, QMarginsF(2.96, 2.96, 6, 6));
        const PaneroPrintPaper wide = PaneroPrintSizes::paperFor(a4, QMarginsF(8, 8, 8, 8));
        QCOMPARE(wide.minimumMargins, QMarginsF(8, 8, 8, 8));
        const QPageSize borderless(QSizeF(210, 297), QPageSize::Millimeter, QStringLiteral("A4 Borderless"));
        QCOMPARE(PaneroPrintSizes::paperFor(borderless, QMarginsF()).minimumMargins, QMarginsF());
        // Landscape: the page's right and bottom are the sheet's top and right.
        PaneroPrintLayout layout;
        layout.paper = paper;
        layout.landscapePaper = true;
        QCOMPARE(layout.marginsMm(), QMarginsF(2.96, 6, 6, 2.96));
    }

    /// D-058 L1: a landscape sheet goes to the printer on an upright page,
    /// turned a quarter clockwise (its left edge on the page's top).
    void landscapeOnUprightPage()
    {
        QTemporaryDir dir;
        PaneroPrintLayout layout;
        layout.paper = a4();
        layout.landscapePaper = true;
        layout.cutGuides = false;
        layout.centred = false;
        const QString path = photo(dir, QStringLiteral("red.png"), QSize(1800, 1200), Qt::red);
        layout.addItem(path, QSize(1800, 1200), QStringLiteral("10x15"), QSizeF(101.6, 152.4));
        layout.items[0].landscape = true;
        layout.syncPlacements();
        layout.arrange();
        QVERIFY(layout.printable());
        const QPointF at = layout.placements[0].topLeftMm;
        const QSizeF frame = layout.items[0].frameMm();
        const QSizeF onSheet = layout.placements[0].turned ? frame.transposed() : frame;
        for (bool withLp : {false, true}) {
        // 254 dpi: 10 pixels per mm.
        QImage page;
        if (withLp) {
            const QString pdftoppm = QStandardPaths::findExecutable(QStringLiteral("pdftoppm"));
            if (pdftoppm.isEmpty())
                QSKIP("pdftoppm is not installed");
            QCOMPARE(PaneroPrintRender::writeForPrinter(layout, dir.filePath(QStringLiteral("page.pdf")), nullptr, QString(), false), QString());
            QCOMPARE(QProcess::execute(pdftoppm, {QStringLiteral("-r"), QStringLiteral("254"), QStringLiteral("-png"), QStringLiteral("-singlefile"),
                                                 dir.filePath(QStringLiteral("page.pdf")), dir.filePath(QStringLiteral("page"))}),
                     0);
            page = QImage(dir.filePath(QStringLiteral("page.png")));
        } else {
            // Windows: the printer gets the sheets as pictures
            QCOMPARE(PaneroPrintRender::eachSheet(layout, 254, true, nullptr,
                                                  [&page](int, const QImage &picture) {
                                                      page = picture;
                                                      return QString();
                                                  }),
                     QString());
        }
        QVERIFY(qAbs(page.width() - 2100) <= 2 && qAbs(page.height() - 2970) <= 2); // upright A4
        const QRect box = bounds(page, Qt::red);
        // Across on the sheet → down the page.
        QVERIFY2(qAbs(box.width() - onSheet.height() * 10) <= 3 && qAbs(box.height() - onSheet.width() * 10) <= 3,
                 qPrintable(QStringLiteral("%1x%2").arg(box.width()).arg(box.height())));
        // The sheet's (x, y) lies at the page's (210 − y − height, x).
        QVERIFY2(qAbs(box.left() - (210 - at.y() - onSheet.height()) * 10) <= 3 && qAbs(box.top() - at.x() * 10) <= 3,
                 qPrintable(QStringLiteral("%1,%2 for %3,%4").arg(box.left()).arg(box.top()).arg(at.x()).arg(at.y())));
        }
    }

    /// 6-11: which photo could not be read is always said, and nothing is left behind.
    void namesThePhotoThatCannotBeRead()
    {
        QTemporaryDir dir;
        PaneroPrintLayout layout;
        layout.paper = a4();
        QFile bad(dir.filePath(QStringLiteral("beach.jpg")));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("not a photo");
        bad.close();
        addPage(layout, photo(dir, QStringLiteral("good.png"), QSize(600, 800), Qt::green), QSize(600, 800));
        addPage(layout, bad.fileName(), QSize(600, 800));
        const QString pdf = dir.filePath(QStringLiteral("out.pdf"));
        const QString error = PaneroPrintRender::writePdf(layout, pdf, nullptr);
        QVERIFY2(error.contains(QLatin1String("beach.jpg")), qPrintable(error));
        QVERIFY(!QFile::exists(pdf));
        QStringList written;
        const QString second = PaneroPrintRender::writeImages(layout, {dir.filePath(QStringLiteral("1.jpg")), dir.filePath(QStringLiteral("2.jpg"))}, true, false,
                                                              nullptr, &written);
        QVERIFY2(second.contains(QLatin1String("beach.jpg")), qPrintable(second));
        // one that is gone is said at once
        QVERIFY(bad.remove());
        int asked = 0;
        const QString gone = PaneroPrintRender::writePdf(layout, pdf, [&asked](int, int) { return ++asked > 0; });
        QVERIFY2(gone.contains(QLatin1String("beach.jpg")), qPrintable(gone));
        QCOMPARE(asked, 0);
    }

    /// 6-10: the photos of one sheet are in memory, not all of them.
    void manyPhotosNeedTheMemoryOfAFew()
    {
        QTemporaryDir dir;
        const auto most = [](const std::function<void()> &work) {
            QFile reset(QStringLiteral("/proc/self/clear_refs"));
            if (!reset.open(QIODevice::WriteOnly) || reset.write("5") != 1)
                return -1;
            reset.close();
            work();
            QFile status(QStringLiteral("/proc/self/status"));
            if (!status.open(QIODevice::ReadOnly))
                return -1;
            for (const QByteArray &line : status.readAll().split('\n'))
                if (line.startsWith("VmHWM:"))
                    return line.mid(6).trimmed().split(' ').first().toInt() / 1024;
            return -1;
        };
        const QString path = photo(dir, QStringLiteral("large.png"), QSize(2480, 3508), Qt::darkCyan);
        const auto pages = [&](int count) {
            PaneroPrintLayout layout;
            layout.paper = a4();
            for (int i = 0; i < count; ++i) {
                const QString copy = dir.filePath(QStringLiteral("large-%1.png").arg(i));
                if (!QFile::exists(copy))
                    QFile::copy(path, copy);
                addPage(layout, copy, QSize(2480, 3508));
            }
            return layout;
        };
        const PaneroPrintLayout few = pages(2), many = pages(12);
        QCOMPARE(many.sheets, 12);
        const auto pdf = [&](const PaneroPrintLayout &layout) {
            return most([&]() { QCOMPARE(PaneroPrintRender::writePdf(layout, dir.filePath(QStringLiteral("m.pdf")), nullptr), QString()); });
        };
        const auto jpeg = [&](const PaneroPrintLayout &layout, bool sheets) {
            QStringList files;
            for (int i = 0; i < layout.sheets; ++i)
                files << dir.filePath(QStringLiteral("m%1.jpg").arg(i));
            return most([&]() { QCOMPARE(PaneroPrintRender::writeImages(layout, files, sheets, false, nullptr), QString()); });
        };
        pdf(few); // (the libraries' own first use)
        const int small = pdf(few), large = pdf(many);
        if (small < 0)
            QSKIP("the kernel does not say how much memory was used");
        QVERIFY2(large - small < 100, qPrintable(QStringLiteral("PDF: %1 MB for 2 photos, %2 MB for 12").arg(small).arg(large)));
        for (bool sheets : {true, false}) {
            const int a = jpeg(few, sheets), b = jpeg(many, sheets);
            QVERIFY2(b - a < 100, qPrintable(QStringLiteral("JPEG: %1 MB for 2 photos, %2 MB for 12").arg(a).arg(b)));
        }
    }

    /// 6-3: photos go to the printer with lp: what was chosen goes along, a refusal is heard,
    /// and Stop works as long as lp has not handed them over.
    void printsWithLp()
    {
#ifdef Q_OS_WIN
    QSKIP("lp is a program of Linux");
#endif
        QTemporaryDir dir;
        QFile lp(dir.filePath(QStringLiteral("lp")));
        QVERIFY(lp.open(QIODevice::WriteOnly));
        lp.write("#!/bin/sh\nfor last; do :; done\nprintf '%s\\n' \"$@\" > '" + QFile::encodeName(dir.path()) + "/arguments'\n"
                 "[ -e '" + QFile::encodeName(dir.path()) + "/slow' ] && sleep 20\n"
                 "cp \"$last\" '" + QFile::encodeName(dir.path()) + "/sent.pdf'\n"
                 "[ -e '" + QFile::encodeName(dir.path()) + "/refuse' ] && { echo 'lp: The tray is empty.' >&2; exit 1; }\n"
                 "echo 'request id is Office-7 (1 file(s))'\n");
        lp.close();
        QVERIFY(lp.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", QFile::encodeName(dir.path()) + ':' + path);
        const auto cleanup = [&path]() { qputenv("PATH", path); };
        PaneroPrintLayout layout;
        layout.paper = a4();
        addPage(layout, photo(dir, QStringLiteral("red.png"), QSize(1200, 1600), Qt::red), QSize(1200, 1600));
        addPage(layout, photo(dir, QStringLiteral("blue.png"), QSize(1200, 1600), Qt::blue), QSize(1200, 1600));

        PaneroPrintJob::Job job;
        job.printer = QStringLiteral("Office");
        job.title = QStringLiteral("Two photos");
        job.media = QStringLiteral("A4");
        job.sides = QStringLiteral("one-sided");
        job.copies = 2;
        job.options = {{QStringLiteral("print-scaling"), QStringLiteral("none")}, {QStringLiteral("MediaType"), QStringLiteral("Glossy \"X\"")}};
        const QString error = PaneroPrintJob::send(layout, job, nullptr);
        QFile arguments(dir.filePath(QStringLiteral("arguments")));
        QVERIFY(arguments.open(QIODevice::ReadOnly));
        QStringList given = QString::fromUtf8(arguments.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        arguments.close();
        const QString file = given.takeLast();
        const bool gone = !QFile::exists(file);
        QFile::setPermissions(dir.path(), QFile::permissions(dir.path()));
        QFile(dir.filePath(QStringLiteral("refuse"))).open(QIODevice::WriteOnly);
        const QString refused = PaneroPrintJob::send(layout, job, nullptr);
        QFile::remove(dir.filePath(QStringLiteral("refuse")));
        QFile(dir.filePath(QStringLiteral("slow"))).open(QIODevice::WriteOnly);
        QElapsedTimer timer;
        timer.start();
        const QString stopped = PaneroPrintJob::send(layout, job, [&timer](int, int) { return timer.elapsed() < 3000; });
        const qint64 took = timer.elapsed();
        cleanup();
        QCOMPARE(error, QString());
        QCOMPARE(given, (QStringList{QStringLiteral("-d"), QStringLiteral("Office"), QStringLiteral("-t"), QStringLiteral("Two photos"), QStringLiteral("-n"),
                                     QStringLiteral("2"), QStringLiteral("-o"), QStringLiteral("collate=true"), QStringLiteral("-o"), QStringLiteral("media=A4"),
                                     QStringLiteral("-o"), QStringLiteral("sides=one-sided"), QStringLiteral("-o"), QStringLiteral("print-scaling=none"),
                                     QStringLiteral("-o"), QStringLiteral("MediaType=\"Glossy \\\"X\\\"\""), QStringLiteral("--")}));
        QVERIFY(gone); // the temporary PDF
        QFile sent(dir.filePath(QStringLiteral("sent.pdf")));
        QVERIFY(sent.open(QIODevice::ReadOnly));
        const QByteArray pdf = sent.readAll();
        QVERIFY(pdf.startsWith("%PDF") && pdf.contains("/Count 2"));
        QVERIFY2(refused.contains(QLatin1String("The tray is empty")), qPrintable(refused));
        QVERIFY(!stopped.isEmpty() && took < 10000);
    }

    /// The same with the real lp and a stand-in for CUPS that takes jobs, or refuses them.
    void hearsWhatCupsSays()
    {
        const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
        if (python.isEmpty() || QStandardPaths::findExecutable(QStringLiteral("lp")).isEmpty())
            QSKIP("python3 or lp is not installed");
        QTemporaryDir dir;
        PaneroPrintLayout layout;
        layout.paper = a4();
        addPage(layout, photo(dir, QStringLiteral("red.png"), QSize(600, 800), Qt::red), QSize(600, 800));
        PaneroPrintJob::Job job;
        job.printer = QStringLiteral("Test");
        const QByteArray before = qgetenv("CUPS_SERVER");
        const QString script = QString::fromUtf8(PANERO_SOURCE_DIR "/dev/scripts/lib/fake-cups.py");
        QVERIFY(QFile::exists(script));
        for (bool accepts : {true, false}) {
            const QString port = dir.filePath(accepts ? QStringLiteral("port1") : QStringLiteral("port2"));
            const QString log = dir.filePath(accepts ? QStringLiteral("log1") : QStringLiteral("log2"));
            QProcess server;
            server.start(python, {QStringLiteral("-I"), script, port, log, accepts ? QStringLiteral("accept") : QStringLiteral("refuse")});
            QVERIFY(server.waitForStarted());
            QTRY_VERIFY(QFile::exists(port));
            QFile number(port);
            QVERIFY(number.open(QIODevice::ReadOnly));
            qputenv("CUPS_SERVER", "127.0.0.1:" + number.readAll());
            const QString error = PaneroPrintJob::send(layout, job, nullptr);
            if (before.isEmpty())
                qunsetenv("CUPS_SERVER");
            else
                qputenv("CUPS_SERVER", before);
            server.kill();
            server.waitForFinished();
            if (accepts) {
                QCOMPARE(error, QString());
                QVERIFY(QFile::exists(log + QStringLiteral(".pdf")));
            } else {
                QVERIFY2(error.contains(QLatin1String("not accepting jobs")), qPrintable(error));
            }
        }
    }

    /// The print dialog's choices, as lp gets them.
    void takesTheDialogsChoices()
    {
        PaneroPrintLayout layout;
        layout.paper = a4();
        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        PaneroPrintRender::setUpPrinter(&printer, layout);
        printer.setCopyCount(3);
        printer.setCollateCopies(false);
        printer.setColorMode(QPrinter::GrayScale);
        printer.setDuplex(QPrinter::DuplexShortSide);
        const PaneroPrintJob::Job job = PaneroPrintJob::jobOf(printer, QStringLiteral("x"));
        QCOMPARE(job.media, QStringLiteral("A4"));
        QCOMPARE(job.copies, 3);
        QVERIFY(!job.collate && job.grey);
        // (a PDF has no sides: Qt keeps what is set only for a real printer)
        QCOMPARE(job.sides, printer.duplex() == QPrinter::DuplexShortSide ? QStringLiteral("two-sided-short-edge") : QStringLiteral("one-sided"));
        // black and white is in the pages: no red is left
        const QString pdftoppm = QStandardPaths::findExecutable(QStringLiteral("pdftoppm"));
        if (pdftoppm.isEmpty())
            QSKIP("pdftoppm is not installed");
        QTemporaryDir dir;
        addPage(layout, photo(dir, QStringLiteral("red.png"), QSize(600, 800), Qt::red), QSize(600, 800));
        for (bool grey : {false, true}) {
            const QString pdf = dir.filePath(QStringLiteral("grey.pdf"));
            QCOMPARE(PaneroPrintRender::writeForPrinter(layout, pdf, nullptr, QString(), grey), QString());
            QCOMPARE(QProcess::execute(pdftoppm, {QStringLiteral("-r"), QStringLiteral("30"), QStringLiteral("-png"), QStringLiteral("-singlefile"), pdf,
                                                 dir.filePath(QStringLiteral("grey"))}), 0);
            QCOMPARE(bounds(QImage(dir.filePath(QStringLiteral("grey.png"))), Qt::red).isEmpty(), grey);
        }
    }

    void outputs()
    {
        QTemporaryDir dir;
        PaneroPrintLayout layout;
        layout.paper = a4();
        const QString path = photo(dir, QStringLiteral("blue.png"), QSize(3000, 2000), Qt::blue);
        layout.addItem(path, QSize(3000, 2000), QStringLiteral("10x15"), QSizeF(100, 150));
        layout.syncPlacements();
        // PDF: one A4 page.
        const QString pdf = dir.filePath(QStringLiteral("out.pdf"));
        QCOMPARE(PaneroPrintRender::writePdf(layout, pdf, nullptr), QString());
        QFile file(pdf);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray data = file.readAll();
        QVERIFY(data.startsWith("%PDF"));
        QVERIFY(data.contains("/MediaBox [0 0 595"));
        // Each photo: 10 × 15 cm at 300 ppi, with its resolution set.
        // The names the Save popup plans (D-054 S2): numbers only for several.
        QCOMPARE(PaneroPrintRender::plannedNames(dir.path(), QStringLiteral("blue 10x15"), QStringLiteral("jpg"), 1),
                 QStringList{dir.filePath(QStringLiteral("blue 10x15.jpg"))});
        QCOMPARE(PaneroPrintRender::plannedNames(dir.path(), QStringLiteral("Sheet"), QStringLiteral("jpg"), 2),
                 (QStringList{dir.filePath(QStringLiteral("Sheet 1.jpg")), dir.filePath(QStringLiteral("Sheet 2.jpg"))}));
        QCOMPARE(PaneroPrintRender::imageCount(layout, false), 1);
        const QStringList one{dir.filePath(QStringLiteral("blue 10x15.jpg"))};
        QStringList written;
        QCOMPARE(PaneroPrintRender::writeImages(layout, one, false, false, nullptr, &written), QString());
        QCOMPARE(written, one);
        QImage out(written.first());
        QCOMPARE(out.size(), QSize(1772, 1181));
        QVERIFY(qAbs(out.dotsPerMeterX() - 11811) <= 2);
        // Written again keeping existing files (slow drives): a new name.
        written.clear();
        QCOMPARE(PaneroPrintRender::writeImages(layout, one, false, true, nullptr, &written), QString());
        QVERIFY(written.first().endsWith(QLatin1String("blue 10x15 (2).jpg")));
        // Replacing (asked in the popup): the same name.
        written.clear();
        QCOMPARE(PaneroPrintRender::writeImages(layout, one, false, false, nullptr, &written), QString());
        QCOMPARE(written, one);
        // Too few names: an error, nothing written.
        QVERIFY(!PaneroPrintRender::writeImages(layout, {}, false, false, nullptr, &written).isEmpty());
        // Whole sheets: A4 at 300 ppi.
        written.clear();
        QCOMPARE(PaneroPrintRender::writeImages(layout, {dir.filePath(QStringLiteral("a4.jpg"))}, true, false, nullptr, &written), QString());
        QCOMPARE(QImageReader(written.first()).size(), QSize(2480, 3508));
        // Turned a quarter for the print: an upright 10 × 15.
        layout.items[0].turns = 1;
        layout.items[0].landscape = false;
        written.clear();
        QCOMPARE(PaneroPrintRender::writeImages(layout, one, false, false, nullptr, &written), QString());
        QCOMPARE(QImageReader(written.first()).size(), QSize(1181, 1772));
        // A 10 × 15 sheet for a photo kiosk: 1200 × 1800 pixels, no edge (D-053 S5).
        for (const auto &paper : PaneroPrintSizes::papers())
            if (paper.key == QLatin1String("4x6"))
                layout.paper = paper;
        layout.items[0].sizeKey = QStringLiteral("page");
        layout.updatePageItems();
        layout.arrange();
        QVERIFY(layout.printable());
        written.clear();
        QCOMPARE(PaneroPrintRender::writeImages(layout, {dir.filePath(QStringLiteral("kiosk.jpg"))}, true, false, nullptr, &written), QString());
        QCOMPARE(QImageReader(written.first()).size(), QSize(1200, 1800));
        const QImage sheet(written.first());
        // The photo reaches the corners (blue, not white).
        QVERIFY(qBlue(sheet.pixel(2, 2)) > 200 && qRed(sheet.pixel(2, 2)) < 60);
        QVERIFY(qBlue(sheet.pixel(1197, 1797)) > 200 && qRed(sheet.pixel(1197, 1797)) < 60);
        // The original is unchanged.
        QCOMPARE(QImage(path).size(), QSize(3000, 2000));
    }
};

QTEST_MAIN(PaneroPrintTest)
#include "paneroprinttest.moc"

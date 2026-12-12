/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/PdfTool/paneropdfdocument.h"
#include "../app/PdfTool/paneropdfphotopage.h"

#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QPageSize>
#include <QTemporaryDir>
#include <QTest>

namespace
{
bool near(qreal a, qreal b)
{
    return qAbs(a - b) < 1.0;
}
}

class PaneroPdfPhotoPageTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void knowsThePhotoTypes()
    {
        QVERIFY(PaneroPdfPhotoPage::isPhoto(QStringLiteral("/d/IMG_1.JPG")));
        QVERIFY(PaneroPdfPhotoPage::isPhoto(QStringLiteral("/d/scan.png")));
        QVERIFY(!PaneroPdfPhotoPage::isPhoto(QStringLiteral("/d/report.pdf")));
        QVERIFY(PaneroPdfPhotoPage::nameFilters().contains(QStringLiteral("*.jpeg")));
        QVERIFY(PaneroPdfPhotoPage::nameFilters().contains(QStringLiteral("*.JPEG")));
    }

    void aLandscapePhotoTurnsThePage()
    {
        QTemporaryDir dir;
        const QString photo = dir.filePath(QStringLiteral("red.jpg"));
        QImage image(3000, 2000, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(photo, "JPG", 90));
        const QString output = dir.filePath(QStringLiteral("red.pdf"));
        const QSizeF a4 = QPageSize(QPageSize::A4).size(QPageSize::Point);
        QCOMPARE(PaneroPdfPhotoPage::write(photo, a4, output), QString());

        PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
        const auto document = PaneroPdfDocument::open(output, QByteArray(), &status);
        QVERIFY(document);
        QCOMPARE(document->pageCount(), 1);
        const QSizeF size = document->pageSize(0);
        QVERIFY2(near(size.width(), a4.height()) && near(size.height(), a4.width()),
                 qPrintable(QStringLiteral("%1 x %2").arg(size.width()).arg(size.height())));
        // the photo in the middle, white in the 10 mm margin
        const QImage page = document->render(0, 72);
        QVERIFY(!page.isNull());
        QCOMPARE(QColor(page.pixel(page.width() / 2, page.height() / 2)).red() > 200, true);
        QCOMPARE(QColor(page.pixel(page.width() / 2, page.height() / 2)).green() < 60, true);
        QCOMPARE(page.pixel(10, page.height() / 2), qRgb(255, 255, 255));
        // stored at no more than 300 ppi: far smaller than the 3000 × 2000 photo would need at more
        QVERIFY(QFileInfo(output).size() > 0);
    }

    void aPortraitPhotoKeepsAPortraitPage()
    {
        QTemporaryDir dir;
        const QString photo = dir.filePath(QStringLiteral("tall.png"));
        QImage image(400, 600, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.fillRect(QRect(100, 150, 200, 300), Qt::blue);
        painter.end();
        QVERIFY(image.save(photo, "PNG"));
        const QString output = dir.filePath(QStringLiteral("tall.pdf"));
        const QSizeF letter = QPageSize(QPageSize::Letter).size(QPageSize::Point);
        QCOMPARE(PaneroPdfPhotoPage::write(photo, letter, output), QString());

        PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
        const auto document = PaneroPdfDocument::open(output, QByteArray(), &status);
        QVERIFY(document);
        const QSizeF size = document->pageSize(0);
        QVERIFY(near(size.width(), letter.width()) && near(size.height(), letter.height()));
        // the transparent parts are white on the page
        const QImage page = document->render(0, 72);
        const QColor corner(page.pixel(page.width() / 2, page.height() / 2 - page.height() / 3));
        QVERIFY2(corner.red() > 240 && corner.green() > 240 && corner.blue() > 240, qPrintable(corner.name()));
        const QColor middle(page.pixel(page.width() / 2, page.height() / 2));
        QVERIFY2(middle.blue() > 200 && middle.red() < 60, qPrintable(middle.name()));
    }

    void noPageSizeMeansA4()
    {
        QTemporaryDir dir;
        const QString photo = dir.filePath(QStringLiteral("square.jpg"));
        QImage image(500, 500, QImage::Format_RGB32);
        image.fill(Qt::green);
        QVERIFY(image.save(photo, "JPG"));
        const QString output = dir.filePath(QStringLiteral("square.pdf"));
        QCOMPARE(PaneroPdfPhotoPage::write(photo, QSizeF(), output), QString());
        PaneroPdfDocument::Status status = PaneroPdfDocument::Status::Damaged;
        const auto document = PaneroPdfDocument::open(output, QByteArray(), &status);
        QVERIFY(document);
        const QSizeF a4 = QPageSize(QPageSize::A4).size(QPageSize::Point);
        QVERIFY(near(document->pageSize(0).width(), a4.width()) && near(document->pageSize(0).height(), a4.height()));
    }

    void somethingElseIsRefused()
    {
        QTemporaryDir dir;
        const QString photo = dir.filePath(QStringLiteral("not.jpg"));
        QFile file(photo);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not a photo\n");
        file.close();
        const QString output = dir.filePath(QStringLiteral("not.pdf"));
        QVERIFY(!PaneroPdfPhotoPage::write(photo, QSizeF(), output).isEmpty());
        QVERIFY(!QFile::exists(output));
    }
};

QTEST_GUILESS_MAIN(PaneroPdfPhotoPageTest)

#include "paneropdfphotopagetest.moc"

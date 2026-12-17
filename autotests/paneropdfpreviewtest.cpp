/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/PdfTool/paneropdfpreview.h"

#include <QFile>
#include <QPainter>
#include <QPdfWriter>
#include <QTemporaryDir>
#include <QTest>

class PaneroPdfPreviewTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void rendersAPageWithTheLayout()
    {
        QTemporaryDir dir;
        const QString doc = dir.filePath(QStringLiteral("doc.pdf"));
        {
            QPdfWriter writer(doc);
            writer.setTitle(QStringLiteral("Quick View test"));
            QPainter p(&writer);
            p.fillRect(QRect(0, 0, 2000, 2000), Qt::black);
            writer.newPage();
            p.fillRect(QRect(0, 0, 1000, 1000), Qt::blue);
        }
        PaneroPdfPreview::Renderer renderer;
        PaneroPageRenderer::Result r = renderer.renderPage(doc, 0, 400, true);
        QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
        QCOMPARE(r.pageCount, 2);
        QCOMPARE(r.pageSizes.size(), 2);
        QVERIFY(r.pageSizes.first().isValid());
        QCOMPARE(r.title, QStringLiteral("Quick View test"));
        QVERIFY(qAbs(r.page.width() - 400) <= 2);
        r = renderer.renderPage(doc, 7, 300, false);
        QCOMPARE(r.pageIndex, 1); // the last page
        QVERIFY(r.pageSizes.isEmpty());
    }

    void namesWhatIsWrong()
    {
        QTemporaryDir dir;
        const QString bad = dir.filePath(QStringLiteral("bad.pdf"));
        QFile file(bad);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("%PDF-1.4 nothing");
        file.close();
        QCOMPARE(PaneroPdfPreview::render(bad, 0, 300, false).error, QStringLiteral("open"));
        QVERIFY(PaneroPdfPreview::render(dir.filePath(QStringLiteral("missing.pdf")), 0, 300, false).page.isNull());
    }
};

QTEST_GUILESS_MAIN(PaneroPdfPreviewTest)

#include "paneropdfpreviewtest.moc"

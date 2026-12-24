/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Test fixture generator (Phase 25A, TOOLS-SPEC §9): PDFs made with Qt's own PDF
// writer, so the PDF tests need no sample files from anyone.
//
//   panero-fixture-pdf OUT.pdf [--pages N] [--mixed] [--title TEXT]
//   panero-fixture-pdf OUT.pdf --form | --shared | --signature
//
// Each page shows its number large, a line of searchable text ("Panero fixture page N
// of M") and a coloured block. --mixed cycles A4 portrait, US Letter, A5 landscape and
// A3, for the page-size tests. --form writes the two-page form of Fill & Sign's tests
// instead (panerofixtureform.h), --shared a form whose fields share their names,
// --signature a page that says it is digitally signed.

#include "panerofixtureform.h"

#include <QCommandLineParser>
#include <QFile>
#include <QGuiApplication>
#include <QPageLayout>
#include <QPainter>
#include <QPdfWriter>

#include <cstdio>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv); // fonts
    QCommandLineParser parser;
    parser.addPositionalArgument(QStringLiteral("out"), QStringLiteral("the PDF to write"));
    parser.addOption({QStringLiteral("pages"), QStringLiteral("number of pages"), QStringLiteral("n"), QStringLiteral("3")});
    parser.addOption({QStringLiteral("mixed"), QStringLiteral("mixed page sizes and orientations")});
    parser.addOption({QStringLiteral("title"), QStringLiteral("document title"), QStringLiteral("text"), QStringLiteral("Panero fixture")});
    parser.addOption({QStringLiteral("form"), QStringLiteral("a PDF form (text fields, check box, radio buttons, lists)")});
    parser.addOption({QStringLiteral("shared"), QStringLiteral("a PDF form whose fields share their names")});
    parser.addOption({QStringLiteral("signature"), QStringLiteral("a page with a digital signature (not a real one)")});
    parser.addHelpOption();
    parser.process(app);
    if (parser.positionalArguments().size() != 1)
        parser.showHelp(2);
    const QByteArray bytes = parser.isSet(QStringLiteral("form")) ? paneroFormPdf()
        : parser.isSet(QStringLiteral("shared"))                 ? paneroSharedFieldsPdf()
        : parser.isSet(QStringLiteral("signature"))              ? paneroSignaturePdf(true)
                                                                 : QByteArray();
    if (!bytes.isEmpty()) {
        QFile file(parser.positionalArguments().first());
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) < 0) {
            fprintf(stderr, "cannot write %s\n", qPrintable(file.fileName()));
            return 1;
        }
        return 0;
    }
    const int pages = qMax(1, parser.value(QStringLiteral("pages")).toInt());
    const bool mixed = parser.isSet(QStringLiteral("mixed"));

    QPdfWriter writer(parser.positionalArguments().first());
    writer.setTitle(parser.value(QStringLiteral("title")));
    writer.setCreator(QStringLiteral("panero-fixture-pdf"));
    writer.setResolution(144);
    const QList<QPageLayout> layouts{
        QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(15, 15, 15, 15)),
        QPageLayout(QPageSize(QPageSize::Letter), QPageLayout::Portrait, QMarginsF(15, 15, 15, 15)),
        QPageLayout(QPageSize(QPageSize::A5), QPageLayout::Landscape, QMarginsF(10, 10, 10, 10)),
        QPageLayout(QPageSize(QPageSize::A3), QPageLayout::Portrait, QMarginsF(20, 20, 20, 20)),
    };
    writer.setPageLayout(layouts.first());
    const QList<QColor> colours{QColor(0x2b, 0x6c, 0xd4), QColor(0xd9, 0x48, 0x3b), QColor(0x2e, 0x9e, 0x6a), QColor(0xe0, 0xa1, 0x1b)};

    QPainter p;
    for (int i = 0; i < pages; ++i) {
        if (i > 0) {
            if (mixed)
                writer.setPageLayout(layouts.at(i % layouts.size()));
            writer.newPage();
        }
        if (i == 0 && !p.begin(&writer)) {
            fprintf(stderr, "cannot write %s\n", qPrintable(parser.positionalArguments().first()));
            return 1;
        }
        const QRect page = p.viewport();
        p.fillRect(QRect(page.left(), page.top(), page.width(), page.height() / 6), colours.at(i % colours.size()));
        QFont big = p.font();
        big.setPixelSize(page.height() / 5);
        big.setBold(true);
        p.setFont(big);
        p.setPen(Qt::black);
        p.drawText(page, Qt::AlignCenter, QString::number(i + 1));
        QFont small = p.font();
        small.setPixelSize(qMax(12, page.height() / 50));
        small.setBold(false);
        p.setFont(small);
        p.drawText(page.adjusted(0, 0, 0, -page.height() / 20), Qt::AlignHCenter | Qt::AlignBottom,
                   QStringLiteral("Panero fixture page %1 of %2").arg(i + 1).arg(pages));
    }
    p.end();
    return 0;
}

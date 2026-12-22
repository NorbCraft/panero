/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ToolKit/paneromarkup.h"

#include <QGuiApplication>
#include <QPainter>
#include <QTest>

namespace
{
PaneroMarkupItem item(PaneroMarkupItem::Kind kind, const QVector<QPointF> &points)
{
    PaneroMarkupItem result;
    result.kind = kind;
    result.points = points;
    return result;
}

bool reddish(QRgb pixel)
{
    return qRed(pixel) > 180 && qGreen(pixel) < 120 && qBlue(pixel) < 120;
}

/// Stripes of black and white, one pixel wide: blurring makes them grey.
QImage stripes(int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            image.setPixel(x, y, (x % 2) ? qRgb(255, 255, 255) : qRgb(0, 0, 0));
    return image;
}
}

class PaneroMarkupTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void storesEveryKind();
    void skipsWhatItCannotRead();
    void findsTheTopmostItem();
    void movesItems();
    void drawsShapesAtAnySize();
    void blursAndPixelatesOnlyTheArea();
    void highlightsSeeThrough();
    void writesText();
};

void PaneroMarkupTest::storesEveryKind()
{
    PaneroMarkup items;
    items << item(PaneroMarkupItem::Kind::Arrow, {QPointF(0.1, 0.2), QPointF(0.5, 0.6)});
    items << item(PaneroMarkupItem::Kind::Rectangle, {QPointF(0.2, 0.2), QPointF(0.4, 0.3)});
    items << item(PaneroMarkupItem::Kind::Ellipse, {QPointF(0.3, 0.2), QPointF(0.6, 0.9)});
    PaneroMarkupItem text = item(PaneroMarkupItem::Kind::Text, {QPointF(0.05, 0.05)});
    text.text = QStringLiteral("Hier\nzweite Zeile – ü");
    text.colour = QColor(255, 255, 255);
    text.width = 3;
    items << text;
    PaneroMarkupItem highlight = item(PaneroMarkupItem::Kind::Highlight, {QPointF(0.1, 0.5), QPointF(0.2, 0.52), QPointF(0.3, 0.5)});
    highlight.colour = QColor(255, 220, 0);
    highlight.width = 1;
    items << highlight;
    items << item(PaneroMarkupItem::Kind::Blur, {QPointF(0.7, 0.7), QPointF(0.9, 0.8)});
    items << item(PaneroMarkupItem::Kind::Pixelate, {QPointF(0.0, 0.0), QPointF(0.25, 0.125)});

    const PaneroMarkup back = PaneroMarkupOps::fromJson(PaneroMarkupOps::toJson(items));
    QCOMPARE(back.size(), items.size());
    for (int i = 0; i < items.size(); ++i)
        QVERIFY2(back.at(i) == items.at(i), qPrintable(QString::number(i)));
    QVERIFY(PaneroMarkupOps::fromJson(PaneroMarkupOps::toJson(PaneroMarkup())).isEmpty());
}

void PaneroMarkupTest::skipsWhatItCannotRead()
{
    const PaneroMarkup items = PaneroMarkupOps::fromJson(
        QStringLiteral("[{\"k\":\"star\",\"p\":[[0,0],[1,1]]},{\"k\":\"arrow\",\"p\":[]},{\"k\":\"rectangle\",\"p\":[[0,0],[0.5,0.5]],\"w\":9}]"));
    QCOMPARE(items.size(), 1);
    QCOMPARE(items.first().kind, PaneroMarkupItem::Kind::Rectangle);
    QCOMPARE(items.first().width, 3);
    QVERIFY(PaneroMarkupOps::fromJson(QStringLiteral("not json")).isEmpty());
}

void PaneroMarkupTest::findsTheTopmostItem()
{
    const QSizeF size(1000, 500);
    PaneroMarkup items;
    items << item(PaneroMarkupItem::Kind::Rectangle, {QPointF(0.1, 0.1), QPointF(0.5, 0.5)});
    items << item(PaneroMarkupItem::Kind::Arrow, {QPointF(0.2, 0.3), QPointF(0.8, 0.3)});
    // on the arrow (which is above the rectangle), near it, far from it
    QCOMPARE(PaneroMarkupOps::itemAt(items, QPointF(0.3, 0.3), size), 1);
    QCOMPARE(PaneroMarkupOps::itemAt(items, QPointF(0.7, 0.305), size), 1);
    QCOMPARE(PaneroMarkupOps::itemAt(items, QPointF(0.7, 0.4), size), -1);
    // inside the rectangle but off the arrow
    QCOMPARE(PaneroMarkupOps::itemAt(items, QPointF(0.15, 0.45), size), 0);
    QCOMPARE(PaneroMarkupOps::itemAt(items, QPointF(0.9, 0.9), size), -1);
}

void PaneroMarkupTest::movesItems()
{
    const PaneroMarkupItem arrow = item(PaneroMarkupItem::Kind::Arrow, {QPointF(0.1, 0.2), QPointF(0.5, 0.6)});
    const PaneroMarkupItem moved = PaneroMarkupOps::moved(arrow, QPointF(0.1, -0.1));
    QCOMPARE(moved.points.at(0), QPointF(0.2, 0.1));
    QCOMPARE(moved.points.at(1), QPointF(0.6, 0.5));
    QCOMPARE(PaneroMarkupOps::bounds(moved, QSizeF(100, 100)), QRectF(QPointF(0.2, 0.1), QPointF(0.6, 0.5)));
}

void PaneroMarkupTest::drawsShapesAtAnySize()
{
    PaneroMarkup items;
    items << item(PaneroMarkupItem::Kind::Rectangle, {QPointF(0.25, 0.25), QPointF(0.75, 0.75)});
    for (const int side : {200, 800}) {
        QImage image(side, side, QImage::Format_RGB32);
        image.fill(Qt::white);
        PaneroMarkupOps::apply(image, items);
        // the edge is red, the inside and the outside stay white
        QVERIFY(reddish(image.pixel(side / 4, side / 2)));
        QCOMPARE(image.pixel(side / 2, side / 2), qRgb(255, 255, 255));
        QCOMPARE(image.pixel(side / 10, side / 2), qRgb(255, 255, 255));
    }
    // the line grows with the photo
    PaneroMarkupItem line = items.first();
    QVERIFY(PaneroMarkupOps::lineWidth(line, QSizeF(4000, 3000)) > 3 * PaneroMarkupOps::lineWidth(line, QSizeF(1000, 750)) - 0.01);
    line.width = 3;
    QVERIFY(PaneroMarkupOps::lineWidth(line, QSizeF(1000, 750)) > PaneroMarkupOps::lineWidth(items.first(), QSizeF(1000, 750)));

    // the arrow: the line and a filled head at its end
    QImage image(400, 400, QImage::Format_RGB32);
    image.fill(Qt::white);
    PaneroMarkupOps::apply(image, {item(PaneroMarkupItem::Kind::Arrow, {QPointF(0.1, 0.5), QPointF(0.9, 0.5)})});
    QVERIFY(reddish(image.pixel(200, 200)));
    QVERIFY(reddish(image.pixel(352, 196)));
    QVERIFY(!reddish(image.pixel(200, 230)));
}

void PaneroMarkupTest::blursAndPixelatesOnlyTheArea()
{
    QImage image = stripes(200, 100);
    PaneroMarkupOps::apply(image, {item(PaneroMarkupItem::Kind::Blur, {QPointF(0.5, 0.0), QPointF(1.0, 1.0)})});
    // left half untouched, right half grey
    QCOMPARE(image.pixel(10, 50), qRgb(0, 0, 0));
    QCOMPARE(image.pixel(11, 50), qRgb(255, 255, 255));
    const int grey = qGray(image.pixel(150, 50));
    QVERIFY2(grey > 60 && grey < 200, qPrintable(QString::number(grey)));

    QImage blocks(400, 400, QImage::Format_RGB32);
    for (int y = 0; y < 400; ++y)
        for (int x = 0; x < 400; ++x)
            blocks.setPixel(x, y, qRgb(x % 256, y % 256, (x * y) % 256));
    const QImage before = blocks;
    PaneroMarkupOps::apply(blocks, {item(PaneroMarkupItem::Kind::Pixelate, {QPointF(0.0, 0.0), QPointF(0.5, 0.5)})});
    QVERIFY(blocks.pixel(1, 1) == blocks.pixel(2, 2)); // inside one block
    QVERIFY(blocks.copy(0, 0, 200, 200) != before.copy(0, 0, 200, 200));
    QCOMPARE(blocks.copy(200, 200, 200, 200), before.copy(200, 200, 200, 200));
}

void PaneroMarkupTest::highlightsSeeThrough()
{
    QImage image(200, 200, QImage::Format_RGB32);
    image.fill(Qt::black);
    PaneroMarkupItem highlight = item(PaneroMarkupItem::Kind::Highlight, {QPointF(0.1, 0.5), QPointF(0.9, 0.5)});
    highlight.colour = QColor(255, 255, 0);
    PaneroMarkupOps::apply(image, {highlight});
    const QRgb pixel = image.pixel(100, 100);
    // yellow, but at about 40 %: black shows through
    QVERIFY2(qRed(pixel) > 60 && qRed(pixel) < 160, qPrintable(QString::number(qRed(pixel))));
    QCOMPARE(qBlue(pixel), 0);
    QCOMPARE(image.pixel(100, 20), qRgb(0, 0, 0));
}

void PaneroMarkupTest::writesText()
{
    PaneroMarkupItem text = item(PaneroMarkupItem::Kind::Text, {QPointF(0.1, 0.1)});
    text.text = QStringLiteral("Panero\nMarkup");
    const QSizeF size(800, 600);
    const QRectF box = PaneroMarkupOps::bounds(text, size);
    QVERIFY(box.width() > 0.05 && box.height() > 0.05);
    QCOMPARE(box.topLeft(), QPointF(0.1, 0.1));
    QImage image(800, 600, QImage::Format_RGB32);
    image.fill(Qt::white);
    PaneroMarkupOps::apply(image, {text});
    int red = 0;
    const QRect inPixels(int(box.left() * 800), int(box.top() * 600), int(box.width() * 800), int(box.height() * 600));
    for (int y = inPixels.top(); y <= inPixels.bottom(); ++y)
        for (int x = inPixels.left(); x <= inPixels.right(); ++x)
            red += reddish(image.pixel(x, y));
    QVERIFY2(red > 200, qPrintable(QString::number(red)));
    // nothing outside the box
    QCOMPARE(image.copy(0, 400, 800, 200), [] {
        QImage white(800, 200, QImage::Format_RGB32);
        white.fill(Qt::white);
        return white;
    }());
    QCOMPARE(PaneroMarkupOps::itemAt({text}, box.center(), size), 0);
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    PaneroMarkupTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "paneromarkuptest.moc"

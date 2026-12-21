/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ImageViewer/paneroimagesimilar.h"

#include <QPainter>
#include <QtTest>

/// Similar photos (PH-8): the hash, the sharpness and the groups.
class PaneroImageSimilarTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void hashes();
    void sharpness();
    void groups();
};

namespace
{
/// A scene: a sky, a sun and a few shapes in @p colour.
QImage scene(const QSize &size, const QColor &colour, int shift = 0)
{
    QImage image(size, QImage::Format_RGB32);
    QPainter painter(&image);
    painter.fillRect(image.rect(), QColor(120, 170, 230));
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(250, 220, 90));
    const qreal s = size.width() / 640.0;
    painter.drawEllipse(QRectF((480 + shift) * s, 60 * s, 90 * s, 90 * s));
    painter.setBrush(colour);
    painter.drawRect(QRectF((60 + shift) * s, 250 * s, 200 * s, 230 * s));
    painter.drawRect(QRectF((330 + shift) * s, 300 * s, 120 * s, 180 * s));
    painter.setBrush(QColor(60, 120, 50));
    painter.drawRect(QRectF(0, 400 * s, size.width(), 80 * s));
    return image;
}

/// A soft version: scaled down and up again.
QImage blurred(const QImage &image)
{
    return image.scaled(image.size() / 6, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
        .scaled(image.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

PaneroImageSimilar::Photo photo(const QString &name, const QDateTime &taken, quint64 hash, double sharpness)
{
    PaneroImageSimilar::Photo p;
    p.path = name;
    p.taken = taken;
    p.hash = hash;
    p.sharpness = sharpness;
    p.valid = true;
    return p;
}
}

void PaneroImageSimilarTest::hashes()
{
    const QImage a = scene(QSize(640, 480), QColor(160, 60, 40));
    // the same scene at another size, a little brighter, a little moved, softer: close
    QCOMPARE(PaneroImageSimilar::distance(PaneroImageSimilar::differenceHash(a), PaneroImageSimilar::differenceHash(scene(QSize(1600, 1200), QColor(160, 60, 40)))), 0);
    QImage brighter = a;
    {
        QPainter painter(&brighter);
        painter.fillRect(brighter.rect(), QColor(255, 255, 255, 25));
    }
    QVERIFY(PaneroImageSimilar::distance(PaneroImageSimilar::differenceHash(a), PaneroImageSimilar::differenceHash(brighter)) <= 4);
    QVERIFY(PaneroImageSimilar::distance(PaneroImageSimilar::differenceHash(a), PaneroImageSimilar::differenceHash(scene(QSize(640, 480), QColor(160, 60, 40), 8))) <= 12);
    QVERIFY(PaneroImageSimilar::distance(PaneroImageSimilar::differenceHash(a), PaneroImageSimilar::differenceHash(blurred(a))) <= 8);
    // another view: far
    QImage other(640, 480, QImage::Format_RGB32);
    {
        QPainter painter(&other);
        QLinearGradient gradient(0, 0, 640, 0);
        gradient.setColorAt(0, Qt::white);
        gradient.setColorAt(1, Qt::black);
        painter.fillRect(other.rect(), gradient);
    }
    QVERIFY(PaneroImageSimilar::distance(PaneroImageSimilar::differenceHash(a), PaneroImageSimilar::differenceHash(other)) > 20);
    QCOMPARE(PaneroImageSimilar::distance(0, ~quint64(0)), 64);
}

void PaneroImageSimilarTest::sharpness()
{
    const QImage sharp = scene(QSize(640, 480), QColor(160, 60, 40));
    QVERIFY(PaneroImageSimilar::sharpness(sharp) > 2 * PaneroImageSimilar::sharpness(blurred(sharp)));
    QImage flat(64, 64, QImage::Format_RGB32);
    flat.fill(Qt::gray);
    QCOMPARE(PaneroImageSimilar::sharpness(flat), 0.0);
}

void PaneroImageSimilarTest::groups()
{
    const QDateTime t0(QDate(2026, 3, 9), QTime(10, 0, 0));
    const quint64 h = 0x0F0F0F0F0F0F0F0FULL;
    QVector<PaneroImageSimilar::Photo> photos{
        photo(QStringLiteral("a"), t0, h, 10), // a burst of three
        photo(QStringLiteral("b"), t0.addSecs(1), h ^ 0x3, 30),
        photo(QStringLiteral("c"), t0.addSecs(2), h ^ 0x7, 20),
        photo(QStringLiteral("d"), t0.addSecs(4), ~h, 50), // another view right after
        photo(QStringLiteral("e"), t0.addSecs(300), ~h, 40), // the same view, much later
        photo(QStringLiteral("f"), t0.addSecs(302), ~h ^ 0x1, 60), // and again two seconds after
        photo(QStringLiteral("g"), QDateTime(), h, 99), // no time
    };
    // given out of order
    std::swap(photos[0], photos[2]);
    const auto found = PaneroImageSimilar::groups(photos);
    QCOMPARE(found.size(), 2);
    QStringList first;
    for (int i : found.at(0))
        first << photos.at(i).path;
    QCOMPARE(first, (QStringList{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}));
    QCOMPARE(photos.at(PaneroImageSimilar::best(photos, found.at(0))).path, QStringLiteral("b"));
    QCOMPARE(found.at(1).size(), 2);
    QCOMPARE(photos.at(PaneroImageSimilar::best(photos, found.at(1))).path, QStringLiteral("f"));
}

QTEST_GUILESS_MAIN(PaneroImageSimilarTest)

#include "paneroimagesimilartest.moc"

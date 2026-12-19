/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ImageViewer/paneroconvert.h"

#include <QtTest>

/// Convert & Resize (PH-3): the format, size and name each photo gets.
class PaneroConvertTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void sizes();
    void formats();
    void names();
    void settingsRoundTrip();
};

void PaneroConvertTest::sizes()
{
    PaneroConvert::Settings s;
    QCOMPARE(PaneroConvert::outputSize(s, QSize(4000, 3000)), QSize(4000, 3000));
    s.size = PaneroConvert::Size::Email;
    QCOMPARE(PaneroConvert::outputSize(s, QSize(4000, 3000)), QSize(1600, 1200));
    QCOMPARE(PaneroConvert::outputSize(s, QSize(3000, 4000)), QSize(1200, 1600));
    // never larger than the photo
    QCOMPARE(PaneroConvert::outputSize(s, QSize(800, 600)), QSize(800, 600));
    s.size = PaneroConvert::Size::Web;
    QCOMPARE(PaneroConvert::outputSize(s, QSize(4096, 2048)), QSize(2048, 1024));
    s.size = PaneroConvert::Size::Custom;
    s.custom = 1000;
    QCOMPARE(PaneroConvert::outputSize(s, QSize(3000, 2000)), QSize(1000, 667));
    s.percent = true;
    s.custom = 25;
    QCOMPARE(PaneroConvert::outputSize(s, QSize(3000, 2000)), QSize(750, 500));
    s.custom = 100;
    QCOMPARE(PaneroConvert::outputSize(s, QSize(3000, 2000)), QSize(3000, 2000));
    QCOMPARE(PaneroConvert::outputSize(s, QSize()), QSize());
}

void PaneroConvertTest::formats()
{
    PaneroConvert::Settings s;
    QCOMPARE(PaneroConvert::outputFormat(s, QStringLiteral("/p/a.JPG")), QByteArray("jpeg"));
    QCOMPARE(PaneroConvert::outputFormat(s, QStringLiteral("/p/a.png")), QByteArray("png"));
    QCOMPARE(PaneroConvert::outputFormat(s, QStringLiteral("/p/a.tiff")), QByteArray("tiff"));
    // HEIC, RAW, GIF: JPEG
    QCOMPARE(PaneroConvert::outputFormat(s, QStringLiteral("/p/a.heic")), QByteArray("jpeg"));
    QCOMPARE(PaneroConvert::outputFormat(s, QStringLiteral("/p/a.cr2")), QByteArray("jpeg"));
    QCOMPARE(PaneroConvert::outputFormat(s, QStringLiteral("/p/a.gif")), QByteArray("jpeg"));
    s.format = PaneroConvert::Format::Png;
    QCOMPARE(PaneroConvert::outputFormat(s, QStringLiteral("/p/a.jpg")), QByteArray("png"));
    QCOMPARE(PaneroConvert::suffixFor("tiff"), QStringLiteral("tif"));
    QCOMPARE(PaneroConvert::suffixFor("jpeg"), QStringLiteral("jpg"));
    if (PaneroConvert::canWrite(PaneroConvert::Format::Webp)) {
        s.format = PaneroConvert::Format::Webp;
        QCOMPARE(PaneroConvert::outputFormat(s, QStringLiteral("/p/a.jpg")), QByteArray("webp"));
        QCOMPARE(PaneroConvert::suffixFor("webp"), QStringLiteral("webp"));
    }
}

void PaneroConvertTest::names()
{
    PaneroConvert::Settings s;
    const QDateTime modified(QDate(2025, 1, 2), QTime(3, 4, 5));
    const QDateTime taken(QDate(2024, 7, 8), QTime(9, 10, 11));
    QCOMPARE(PaneroConvert::outputName(s, QStringLiteral("/p/IMG_1.heic"), 1, 1, QDateTime(), modified), QStringLiteral("IMG_1.jpg"));
    s.names = QStringLiteral("[N]-small");
    QCOMPARE(PaneroConvert::outputName(s, QStringLiteral("/p/IMG_1.png"), 1, 1, QDateTime(), modified), QStringLiteral("IMG_1-small.png"));
    // the counter has as many digits as the count needs
    s.names = QStringLiteral("Holiday [C]");
    QCOMPARE(PaneroConvert::outputName(s, QStringLiteral("/p/x.jpg"), 3, 12, QDateTime(), modified), QStringLiteral("Holiday 03.jpg"));
    // the date taken, else the file's date
    s.names = QStringLiteral("[d:YYYY-MM-DD]");
    QVERIFY(PaneroConvert::namesUseDateTaken(s));
    QCOMPARE(PaneroConvert::outputName(s, QStringLiteral("/p/x.jpg"), 1, 1, taken, modified), QStringLiteral("2024-07-08.jpg"));
    QCOMPARE(PaneroConvert::outputName(s, QStringLiteral("/p/x.jpg"), 1, 1, QDateTime(), modified), QStringLiteral("2025-01-02.jpg"));
    s.names = QStringLiteral("[N]");
    QVERIFY(!PaneroConvert::namesUseDateTaken(s));
    QVERIFY(PaneroConvert::namesProblem(s).isEmpty());
    s.names = QStringLiteral("  ");
    QVERIFY(!PaneroConvert::namesProblem(s).isEmpty());
    s.names = QStringLiteral("a/b");
    QVERIFY(!PaneroConvert::namesProblem(s).isEmpty());
}

void PaneroConvertTest::settingsRoundTrip()
{
    PaneroConvert::Settings s;
    s.format = PaneroConvert::Format::Png;
    s.size = PaneroConvert::Size::Custom;
    s.custom = 40;
    s.percent = true;
    s.quality = 77;
    s.removeLocation = true;
    s.names = QStringLiteral("[N]-web");
    const auto back = PaneroConvert::Settings::fromString(s.toString());
    QCOMPARE(int(back.format), int(s.format));
    QCOMPARE(int(back.size), int(s.size));
    QCOMPARE(back.custom, 40);
    QVERIFY(back.percent);
    QCOMPARE(back.quality, 77);
    QVERIFY(back.removeLocation);
    QCOMPARE(back.names, s.names);
    // nonsense and missing keys: the defaults
    const auto empty = PaneroConvert::Settings::fromString(QStringLiteral("{\"size\":99,\"quality\":0}"));
    QCOMPARE(int(empty.size), int(PaneroConvert::Size::Custom));
    QCOMPARE(empty.quality, 1);
    QCOMPARE(empty.names, QStringLiteral("[N]"));
}

QTEST_GUILESS_MAIN(PaneroConvertTest)
#include "paneroconverttest.moc"

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// What's New (D-024): version order, the notes file sections, when the notes
// are shown after a start (never for a new profile).

#include "panerowhatsnewnotes.h"

#include <QFile>
#include <QTest>

using namespace PaneroWhatsNewNotes;

class PaneroWhatsNewTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void normalizesVersions()
    {
        QCOMPARE(normalizedVersion(QStringLiteral("0.1.1 (gitrev: 1234abc)")), QStringLiteral("0.1.1"));
        QCOMPARE(normalizedVersion(QStringLiteral(" v0.2.0 ")), QStringLiteral("0.2.0"));
        QCOMPARE(normalizedVersion(QString()), QString());
    }

    void comparesVersions_data()
    {
        QTest::addColumn<QString>("a");
        QTest::addColumn<QString>("b");
        QTest::addColumn<int>("expected");
        QTest::newRow("equal") << "0.1.1" << "0.1.1" << 0;
        QTest::newRow("missing part is zero") << "0.2" << "0.2.0" << 0;
        QTest::newRow("patch") << "0.1.0" << "0.1.1" << -1;
        QTest::newRow("minor beats patch") << "0.2.0" << "0.1.9" << 1;
        QTest::newRow("numbers, not text") << "0.10.0" << "0.9.0" << 1;
        QTest::newRow("pre-release before release") << "0.1.0-preview.13" << "0.1.0" << -1;
        QTest::newRow("preview 13 after 2") << "0.1.0-preview.13" << "0.1.0-preview.2" << 1;
        QTest::newRow("preview13 after preview2 (no dot)") << "0.1.0-preview13" << "0.1.0-preview2" << 1;
        QTest::newRow("Debian tilde") << "0.2.0~beta1" << "0.2.0" << -1;
        QTest::newRow("pre-release of the next version") << "0.1.1-preview.1" << "0.1.0" << 1;
        QTest::newRow("build metadata ignored") << "0.1.1+git5" << "0.1.1" << 0;
        QTest::newRow("gitrev ignored") << "0.1.1 (gitrev: abc)" << "0.1.1" << 0;
        QTest::newRow("1.0 after 0.x") << "1.0.0" << "0.99.99" << 1;
    }

    void comparesVersions()
    {
        QFETCH(QString, a);
        QFETCH(QString, b);
        QFETCH(int, expected);
        const int c = compareVersions(a, b);
        QCOMPARE(c < 0 ? -1 : (c > 0 ? 1 : 0), expected);
        const int r = compareVersions(b, a);
        QCOMPARE(r < 0 ? -1 : (r > 0 ? 1 : 0), -expected);
    }

    void showsOnlyAfterAnUpdate()
    {
        // a new profile: the first-start assistant runs, no What's New
        QVERIFY(!shouldShowAfterStart(true, QString(), QStringLiteral("0.1.1")));
        QVERIFY(!shouldShowAfterStart(true, QStringLiteral("0.1.0"), QStringLiteral("0.1.1")));
        // same version again: nothing
        QVERIFY(!shouldShowAfterStart(false, QStringLiteral("0.1.1"), QStringLiteral("0.1.1")));
        QVERIFY(!shouldShowAfterStart(false, QStringLiteral("0.1.1"), QStringLiteral("0.1.1 (gitrev: abc)")));
        // an update
        QVERIFY(shouldShowAfterStart(false, QStringLiteral("0.1.0"), QStringLiteral("0.1.1")));
        QVERIFY(shouldShowAfterStart(false, QStringLiteral("0.1.0-preview.13"), QStringLiteral("0.1.1")));
        // updated from a version before What's New existed (no key yet)
        QVERIFY(shouldShowAfterStart(false, QString(), QStringLiteral("0.1.1")));
        // going back to an older version: nothing
        QVERIFY(!shouldShowAfterStart(false, QStringLiteral("0.2.0"), QStringLiteral("0.1.1")));
        // no version known: nothing
        QVERIFY(!shouldShowAfterStart(false, QStringLiteral("0.1.0"), QString()));
    }

    void parsesSections()
    {
        const QString md = QStringLiteral(
            "# What's new\n"
            "Maintainer note before the first section.\n"
            "\n"
            "## 0.2.0\n"
            "\n"
            "- Image viewer\n"
            "\n"
            "## Notes\n"
            "not a release\n"
            "## 0.1.1 — December 2026\r\n"
            "- Tabs\r\n"
            "- F1 shortcut overview\r\n"
            "\n"
            "## 0.1.0\n"
            "- First release\n");
        const QVector<Section> s = parseSections(md);
        QCOMPARE(s.size(), 3);
        QCOMPARE(s.at(0).version, QStringLiteral("0.2.0"));
        QCOMPARE(s.at(0).body, QStringLiteral("- Image viewer"));
        QCOMPARE(s.at(1).version, QStringLiteral("0.1.1"));
        QCOMPARE(s.at(1).title, QStringLiteral("0.1.1 — December 2026"));
        QCOMPARE(s.at(1).body, QStringLiteral("- Tabs\n- F1 shortcut overview"));
        QCOMPARE(s.at(2).version, QStringLiteral("0.1.0"));

        // after an update from 0.1.0: the two newer sections, newest first
        QVector<Section> since = sectionsSince(s, QStringLiteral("0.1.0"));
        QCOMPARE(since.size(), 2);
        QCOMPARE(since.at(0).version, QStringLiteral("0.2.0"));
        QCOMPARE(since.at(1).version, QStringLiteral("0.1.1"));
        // from a pre-release of 0.1.0 the 0.1.0 section is new as well
        QCOMPARE(sectionsSince(s, QStringLiteral("0.1.0-preview.13")).size(), 3);
        // no version seen yet: only the newest section
        since = sectionsSince(s, QString());
        QCOMPARE(since.size(), 1);
        QCOMPARE(since.at(0).version, QStringLiteral("0.2.0"));
        // nothing newer
        QVERIFY(sectionsSince(s, QStringLiteral("0.2.0")).isEmpty());

        const QString shown = toMarkdown(sectionsSince(s, QStringLiteral("0.1.0")));
        QVERIFY(shown.startsWith(QStringLiteral("## Panero 0.2.0\n\n- Image viewer")));
        QVERIFY(shown.contains(QStringLiteral("## Panero 0.1.1 — December 2026")));
        QVERIFY(!shown.contains(QStringLiteral("not a release")));
    }

    void shippedNotesHaveSections()
    {
        // the file in the source tree: at least one release section, newest first, with bullets
        QFile file(QStringLiteral(PANERO_WHATSNEW_FILE));
        QVERIFY2(file.open(QIODevice::ReadOnly), PANERO_WHATSNEW_FILE);
        const QVector<Section> s = parseSections(QString::fromUtf8(file.readAll()));
        QVERIFY(!s.isEmpty());
        for (int i = 0; i < s.size(); ++i) {
            QVERIFY2(s.at(i).body.contains(QStringLiteral("- ")), qPrintable(s.at(i).title));
            if (i > 0)
                QVERIFY2(compareVersions(s.at(i - 1).version, s.at(i).version) > 0, "sections are newest first");
        }
    }
};

QTEST_GUILESS_MAIN(PaneroWhatsNewTest)

#include "panerowhatsnewtest.moc"

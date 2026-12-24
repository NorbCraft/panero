/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/PdfTool/paneropdfpageedit.h"

#include <QTest>

namespace
{
/// "1 2 3r 4": the pages as 1-based numbers, "r" per quarter turn, "b2" for page 2 of the second file.
QString describe(const PaneroPdfPageEdit &edit)
{
    QStringList parts;
    for (const auto &p : edit.pages())
        parts << (p.source ? QStringLiteral("%1%2").arg(QChar('a' + p.source)).arg(p.page + 1) : QString::number(p.page + 1))
                + QString(p.turns, QLatin1Char('r'));
    return parts.join(QLatin1Char(' '));
}
}

class PaneroPdfPageEditTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void rotatesAndUndoes()
    {
        PaneroPdfPageEdit edit;
        edit.reset(QStringLiteral("/d/a.pdf"), 4);
        QVERIFY(!edit.isChanged());
        edit.rotate({1, 2}, 1);
        QCOMPARE(describe(edit), QStringLiteral("1 2r 3r 4"));
        edit.rotate({2}, -1);
        QCOMPARE(describe(edit), QStringLiteral("1 2r 3 4"));
        edit.rotate({1}, -2);
        QCOMPARE(describe(edit), QStringLiteral("1 2rrr 3 4"));
        QVERIFY(edit.isChanged());
        edit.undo();
        edit.undo();
        QCOMPARE(describe(edit), QStringLiteral("1 2r 3r 4"));
        edit.redo();
        QCOMPARE(describe(edit), QStringLiteral("1 2r 3 4"));
        edit.undo();
        edit.undo();
        QVERIFY(!edit.isChanged());
        QVERIFY(!edit.canUndo());
        QVERIFY(edit.canRedo());
        edit.rotate({0}, 4); // a whole turn changes nothing and is no step
        QVERIFY(edit.canRedo());
    }

    void removesButNeverAll()
    {
        PaneroPdfPageEdit edit;
        edit.reset(QStringLiteral("a.pdf"), 3);
        QVERIFY(!edit.remove({0, 1, 2}));
        QVERIFY(!edit.canUndo());
        QVERIFY(edit.remove({2, 0, 2}));
        QCOMPARE(describe(edit), QStringLiteral("2"));
        QVERIFY(edit.isChanged());
        PaneroPdfPageEdit tail;
        tail.reset(QStringLiteral("a.pdf"), 3);
        tail.remove({2});
        QVERIFY(tail.isChanged()); // fewer pages at the end
    }

    void moves_data()
    {
        QTest::addColumn<QList<int>>("rows");
        QTest::addColumn<int>("before");
        QTest::addColumn<QString>("result");
        QTest::addColumn<QList<int>>("newRows");
        QTest::newRow("one down") << QList<int>{0} << 3 << "2 3 1 4 5" << QList<int>{2};
        QTest::newRow("one up") << QList<int>{3} << 1 << "1 4 2 3 5" << QList<int>{1};
        QTest::newRow("two apart to the end") << QList<int>{0, 2} << 5 << "2 4 5 1 3" << QList<int>{3, 4};
        QTest::newRow("two to the start") << QList<int>{3, 1} << 0 << "2 4 1 3 5" << QList<int>{0, 1};
        QTest::newRow("onto itself") << QList<int>{2} << 2 << "1 2 3 4 5" << QList<int>{2};
        QTest::newRow("just after itself") << QList<int>{2} << 3 << "1 2 3 4 5" << QList<int>{2};
    }
    void moves()
    {
        QFETCH(QList<int>, rows);
        QFETCH(int, before);
        QFETCH(QString, result);
        QFETCH(QList<int>, newRows);
        PaneroPdfPageEdit edit;
        edit.reset(QStringLiteral("a.pdf"), 5);
        QCOMPARE(edit.move(rows, before), newRows);
        QCOMPARE(describe(edit), result);
        QCOMPARE(edit.canUndo(), result != QStringLiteral("1 2 3 4 5"));
    }

    void insertsAnotherFile()
    {
        PaneroPdfPageEdit edit;
        edit.reset(QStringLiteral("/d/a.pdf"), 3);
        QCOMPARE(edit.insert(1, QStringLiteral("/d/b.pdf"), 2), QList<int>({1, 2}));
        QCOMPARE(describe(edit), QStringLiteral("1 b1 b2 2 3"));
        QCOMPARE(edit.sources(), QStringList({"/d/a.pdf", "/d/b.pdf"}));
        edit.undo();
        QCOMPARE(describe(edit), QStringLiteral("1 2 3"));
    }

    void buildsQpdfArguments()
    {
        PaneroPdfPageEdit edit;
        edit.reset(QStringLiteral("/d/a.pdf"), 6);
        edit.move({2}, 0); // 3 1 2 4 5 6
        edit.remove({4}); // 3 1 2 4 6
        edit.insert(3, QStringLiteral("/d/b.pdf"), 2); // 3 1 2 b1 b2 4 6
        edit.rotate({0, 3}, 1);
        edit.rotate({6}, 2);
        QCOMPARE(describe(edit), QStringLiteral("3r 1 2 b1r b2 4 6rr"));
        QCOMPARE(edit.qpdfArguments(QStringLiteral("/d/.out.pdf")),
                 QStringList({"/d/a.pdf", "--pages", ".", "3,1-2", "/d/b.pdf", "1-2", ".", "4,6", "--", "--rotate=+90:1,4", "--rotate=+180:7", "/d/.out.pdf"}));
        // some pages only (Extract): numbered in the new file, which starts empty
        QCOMPARE(edit.qpdfArguments(QStringLiteral("/d/x.pdf"), {6, 0}),
                 QStringList({"--empty", "--pages", "/d/a.pdf", "3,6", "--", "--rotate=+90:1", "--rotate=+180:2", "/d/x.pdf"}));
    }

    void restoresFromAnEarlierWindow()
    {
        PaneroPdfPageEdit edit;
        edit.reset(QStringLiteral("/d/a.pdf"), 3);
        QVERIFY(edit.restore({"/d/a.pdf", "/d/b.pdf"}, {{0, 2, 1}, {1, 0, 0}, {0, 0, 0}}));
        QCOMPARE(describe(edit), QStringLiteral("3r b1 1"));
        QVERIFY(edit.isChanged());
        edit.undo(); // one step
        QCOMPARE(describe(edit), QStringLiteral("1 2 3"));
        // a list that does not belong to this file changes nothing
        QVERIFY(!edit.restore({"/d/other.pdf"}, {{0, 0, 0}}));
        QVERIFY(!edit.restore({"/d/a.pdf"}, {{0, 3, 0}}));
        QVERIFY(!edit.restore({"/d/a.pdf"}, {{1, 0, 0}}));
        QVERIFY(!edit.restore({"/d/a.pdf"}, {}));
        QCOMPARE(describe(edit), QStringLiteral("1 2 3"));
        QVERIFY(!edit.isChanged());
    }

    void splits()
    {
        PaneroPdfPageEdit edit;
        edit.reset(QStringLiteral("a.pdf"), 6);
        const auto parts = edit.splitAt({4, 2, 0, 9});
        QCOMPARE(parts.size(), 3);
        QCOMPARE(parts[0], QList<int>({0, 1}));
        QCOMPARE(parts[1], QList<int>({2, 3}));
        QCOMPARE(parts[2], QList<int>({4, 5}));
    }
};

QTEST_GUILESS_MAIN(PaneroPdfPageEditTest)

#include "paneropdfpageedittest.moc"

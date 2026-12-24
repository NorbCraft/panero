/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ImageViewer/paneroeditsession.h"
#include "../app/ToolKit/panerofilesession.h"

#include <QSignalSpy>
#include <QTest>

class PaneroFileSessionTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void startsAtTheRequestedPhoto()
    {
        PaneroFileSession session({QStringLiteral("/a.jpg"), QStringLiteral("/b.jpg")}, 1);
        QCOMPARE(session.current(), 1);
        QCOMPARE(session.currentPath(), QStringLiteral("/b.jpg"));
        QCOMPARE(PaneroFileSession({QStringLiteral("/a.jpg")}, 5).current(), 0);
        QCOMPARE(PaneroFileSession({}, 0).current(), -1);
    }

    void marksBelongToTheSession()
    {
        PaneroFileSession session(photos(), 0);
        session.setMarks({QStringLiteral("/1.jpg"), QStringLiteral("/elsewhere.jpg")});
        QCOMPARE(session.marks(), QSet<QString>{QStringLiteral("/1.jpg")});
        QVERIFY(session.isMarked(1));
        QVERIFY(!session.toggleMark(1));
        QVERIFY(session.toggleMark(3));
        QCOMPARE(session.marks(), QSet<QString>{QStringLiteral("/3.jpg")});
        QVERIFY(!session.toggleMark(17));
    }

    void deletingTheCurrentPhotoShowsTheNextOne()
    {
        PaneroFileSession session(photos(), 2);
        session.setMarks({QStringLiteral("/2.jpg")});
        QVERIFY(session.beginDelete(QStringLiteral("/2.jpg")));
        QVERIFY(!session.beginDelete(QStringLiteral("/3.jpg"))); // one at a time
        QCOMPARE(session.finishDelete(QStringLiteral("/3.jpg"), true), PaneroFileSession::DeleteOutcome::Ignored);
        QCOMPARE(session.finishDelete(QStringLiteral("/2.jpg"), true), PaneroFileSession::DeleteOutcome::CurrentRemoved);
        QCOMPARE(session.currentPath(), QStringLiteral("/3.jpg"));
        QVERIFY(session.marks().isEmpty());
        QVERIFY(!session.deletePending());
    }

    void deletingTheLastPhotoShowsThePreviousOne()
    {
        PaneroFileSession session(photos(), 4);
        QVERIFY(session.beginDelete(QStringLiteral("/4.jpg")));
        QCOMPARE(session.finishDelete(QStringLiteral("/4.jpg"), true), PaneroFileSession::DeleteOutcome::CurrentRemoved);
        QCOMPARE(session.currentPath(), QStringLiteral("/3.jpg"));
    }

    void deletingAnEarlierPhotoKeepsTheCurrentOne()
    {
        PaneroFileSession session(photos(), 3);
        QVERIFY(session.beginDelete(QStringLiteral("/0.jpg")));
        QCOMPARE(session.finishDelete(QStringLiteral("/0.jpg"), true), PaneroFileSession::DeleteOutcome::Removed);
        QCOMPARE(session.current(), 2);
        QCOMPARE(session.currentPath(), QStringLiteral("/3.jpg"));
    }

    void failedOrLastDeletion()
    {
        PaneroFileSession session({QStringLiteral("/only.jpg")}, 0);
        QVERIFY(session.beginDelete(QStringLiteral("/only.jpg")));
        QCOMPARE(session.finishDelete(QStringLiteral("/only.jpg"), false), PaneroFileSession::DeleteOutcome::Kept);
        QCOMPARE(session.count(), 1);
        QVERIFY(session.beginDelete(QStringLiteral("/only.jpg")));
        QCOMPARE(session.finishDelete(QStringLiteral("/only.jpg"), true), PaneroFileSession::DeleteOutcome::Emptied);
        QCOMPARE(session.current(), -1);
        QVERIFY(session.currentPath().isEmpty());
    }

    /// Photos another program deleted (review 5-13): the one shown gives way to the next.
    void takesOutWhatIsGone()
    {
        PaneroFileSession session(photos(), 2);
        session.toggleMark(1);
        session.toggleMark(4);
        QCOMPARE(session.remove({QStringLiteral("/1.jpg"), QStringLiteral("/2.jpg")}), PaneroFileSession::DeleteOutcome::CurrentRemoved);
        QCOMPARE(session.paths(), (QStringList{QStringLiteral("/0.jpg"), QStringLiteral("/3.jpg"), QStringLiteral("/4.jpg")}));
        QCOMPARE(session.currentPath(), QStringLiteral("/3.jpg"));
        QCOMPARE(session.marks(), QSet<QString>{QStringLiteral("/4.jpg")});
        QCOMPARE(session.remove({QStringLiteral("/0.jpg")}), PaneroFileSession::DeleteOutcome::Removed);
        QCOMPARE(session.currentPath(), QStringLiteral("/3.jpg"));
        QCOMPARE(session.remove({QStringLiteral("/unknown.jpg")}), PaneroFileSession::DeleteOutcome::Kept);
        session.setCurrent(1);
        QCOMPARE(session.remove({QStringLiteral("/4.jpg")}), PaneroFileSession::DeleteOutcome::CurrentRemoved);
        QCOMPARE(session.currentPath(), QStringLiteral("/3.jpg"));
        QCOMPARE(session.remove({QStringLiteral("/3.jpg")}), PaneroFileSession::DeleteOutcome::Emptied);
        QCOMPARE(session.current(), -1);
    }

    void closestPhotosForThePanel()
    {
        PaneroFileSession session(photos(), 0);
        QCOMPARE(session.byDistanceFrom(2),
                 (QStringList{QStringLiteral("/2.jpg"), QStringLiteral("/3.jpg"), QStringLiteral("/1.jpg"), QStringLiteral("/4.jpg"),
                              QStringLiteral("/0.jpg")}));
        QCOMPARE(session.byDistanceFrom(4).first(), QStringLiteral("/4.jpg"));
        QCOMPARE(session.byDistanceFrom(4).size(), 5);
    }

    void savedCopyJoinsAfterTheOriginal()
    {
        PaneroFileSession session(photos(), 2);
        // The copy follows the photo being edited; the current photo stays.
        QCOMPARE(session.insertAfter(2, QStringLiteral("/2-edited.jpg")), 3);
        QCOMPARE(session.current(), 2);
        QCOMPARE(session.pathAt(3), QStringLiteral("/2-edited.jpg"));
        QCOMPARE(session.pathAt(4), QStringLiteral("/3.jpg"));
        // A copy of an earlier photo moves the current row on by one.
        QCOMPARE(session.insertAfter(0, QStringLiteral("/other/0-edited.jpg")), 1);
        QCOMPARE(session.current(), 3);
        QCOMPARE(session.currentPath(), QStringLiteral("/2.jpg"));
        // A path already shown is not added twice.
        QCOMPARE(session.insertAfter(4, QStringLiteral("/2-edited.jpg")), 4);
        QCOMPARE(session.count(), 7);
    }

    void editHistory()
    {
        PaneroEditSession edit;
        QSignalSpy changed(&edit, &PaneroEditSession::changed);
        QVERIFY(!edit.dirty());
        QVERIFY(!edit.canUndo());

        PaneroEditRecipe brighter;
        brighter.tone.exposure = 10;
        edit.change(brighter, false); // dragging: no undo step yet
        QVERIFY(edit.dirty());
        QVERIFY(!edit.canUndo());
        edit.change(brighter); // released
        QVERIFY(edit.canUndo());
        edit.change(brighter); // the same recipe adds no step

        PaneroEditRecipe turned = brighter;
        turned.turns = 1;
        edit.change(turned);
        QVERIFY(edit.undo());
        QCOMPARE(edit.recipe(), brighter);
        QVERIFY(edit.canRedo());

        // A new change after undo drops the redo branch.
        PaneroEditRecipe flipped = brighter;
        flipped.flipHorizontal = true;
        edit.change(flipped);
        QVERIFY(!edit.canRedo());
        QVERIFY(edit.undo());
        QVERIFY(edit.undo());
        QVERIFY(!edit.undo());
        QVERIFY(!edit.dirty());

        edit.change(flipped);
        edit.markSaved();
        QVERIFY(!edit.dirty());
        QVERIFY(changed.count() >= 8);
    }

private:
    static QStringList photos()
    {
        QStringList paths;
        for (int i = 0; i < 5; ++i)
            paths << QStringLiteral("/%1.jpg").arg(i);
        return paths;
    }
};

QTEST_GUILESS_MAIN(PaneroFileSessionTest)
#include "panerofilesessiontest.moc"

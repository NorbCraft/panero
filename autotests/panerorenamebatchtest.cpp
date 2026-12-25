/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Multi-Rename's batch (review 1-22) with real files in a temporary folder: a step that
// fails gives the old names back, and when one cannot come back it is named.

#include "../app/Dialogs/panerorenamebatch.h"
#include "../app/JobMan/paneroopjournal.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class PaneroRenameBatchTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    void write(const QString &name) const
    {
        QFile file(m_dir.filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("content of " + name.toUtf8());
    }
    QStringList names() const { return QDir(m_dir.path()).entryList(QDir::Files | QDir::Hidden, QDir::Name); }
    QByteArray content(const QString &name) const
    {
        QFile file(m_dir.filePath(name));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    QString m_error;
    QStringList m_stuck;
    /// runs @p steps; @p meanwhile is called before each step with its number
    void run(const PaneroRenameBatch::Steps &steps, const std::function<void(int, bool)> &meanwhile = {})
    {
        bool done = false;
        m_error.clear();
        m_stuck.clear();
        auto *batch = new PaneroRenameBatch(QUrl::fromLocalFile(m_dir.path()), steps, [this, &done](const QString &error, const QStringList &stuck) {
            m_error = error;
            m_stuck = stuck;
            done = true;
        });
        if (meanwhile)
            connect(batch, &PaneroRenameBatch::progress, this, [meanwhile](int next, int, bool back) { meanwhile(next, back); });
        batch->start();
        QTRY_VERIFY_WITH_TIMEOUT(done, 10000);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        qputenv("XDG_STATE_HOME", QFile::encodeName(m_dir.filePath(QStringLiteral("state"))));
    }

    void init()
    {
        for (const QString &name : names())
            QFile::remove(m_dir.filePath(name));
        for (const char *name : {"a", "b", "c"})
            write(QString::fromLatin1(name));
    }

    void twoNamesAreSwapped()
    {
        const QString hidden = QStringLiteral(".panero-rename-1-0");
        run({{QStringLiteral("a"), hidden}, {QStringLiteral("b"), QStringLiteral("a")}, {hidden, QStringLiteral("b")}});
        QCOMPARE(m_error, QString());
        QCOMPARE(content(QStringLiteral("a")), QByteArray("content of b"));
        QCOMPARE(content(QStringLiteral("b")), QByteArray("content of a"));
        PaneroOperationJournal::self()->flush();
        QCOMPARE(PaneroOperationJournal::self()->interrupted().size(), 0);
    }

    void theJournalKnowsHiddenNames()
    {
        const QString hidden = QStringLiteral(".panero-rename-1-0");
        int known = -1;
        run({{QStringLiteral("a"), hidden}, {QStringLiteral("b"), QStringLiteral("a")}, {hidden, QStringLiteral("b")}}, [&known](int next, bool) {
            if (next == 2) {
                PaneroOperationJournal::self()->flush();
                known = PaneroOperationJournal::self()->interrupted().size();
            }
        });
        QCOMPARE(known, 1);
    }

    void aFailedStepGivesTheOldNamesBack()
    {
        run({{QStringLiteral("a"), QStringLiteral("x")}, {QStringLiteral("b"), QStringLiteral("c")}});
        QVERIFY(!m_error.isEmpty());
        QCOMPARE(m_stuck, QStringList());
        QCOMPARE(names(), QStringList({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}));
    }

    void anOldNameThatCannotComeBackIsNamed()
    {
        // another program makes a new "a" while Panero gives the names back
        run({{QStringLiteral("a"), QStringLiteral("x")}, {QStringLiteral("b"), QStringLiteral("c")}}, [this](int, bool back) {
            if (back)
                write(QStringLiteral("a"));
        });
        QVERIFY(!m_error.isEmpty());
        QCOMPARE(m_stuck.size(), 1);
        QVERIFY2(m_stuck.first().contains(QStringLiteral("“a”")) && m_stuck.first().contains(QStringLiteral("“x”")), qPrintable(m_stuck.first()));
        QVERIFY(QFile::exists(m_dir.filePath(QStringLiteral("x"))));
    }
};

QTEST_MAIN(PaneroRenameBatchTest)
#include "panerorenamebatchtest.moc"

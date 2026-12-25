/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The operations journal (Phase 25A, D-057 C1): beginnings without an end are
// interrupted operations, a line cut off by a crash is skipped, compact() keeps only
// what is still open, and partialFiles() finds exactly what an interrupted copy or
// packing left behind (never an older ".part" file of someone else).

#include "paneroopjournal.h"

#include "panerotestwindows.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <utime.h>

namespace
{
void writeFile(const QString &path, const QByteArray &data = "x")
{
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}

void makeOld(const QString &path)
{
    struct utimbuf times;
    times.actime = times.modtime = QDateTime::currentDateTime().addDays(-3).toSecsSinceEpoch();
    QCOMPARE(::utime(QFile::encodeName(path).constData(), &times), 0);
}

QStringList sorted(QStringList list)
{
    list.sort();
    return list;
}
} // namespace

class PaneroOpJournalTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_home; ///< with the Trash of these tests

    /// how many files of @p folder with this name the Trash has
    int inTrash(const QString &folder, const QString &name) const
    {
#ifdef Q_OS_WIN
        return PaneroTestWindows::recycled(folder, name).size();
#else
        Q_UNUSED(folder)
        return QDir(m_home.filePath(QStringLiteral("Trash/files"))).entryList({name + QLatin1Char('*')}, QDir::Files | QDir::Hidden).size();
#endif
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_DATA_HOME", QFile::encodeName(m_home.path()));
    }

    void interruptedAndEnded()
    {
        QTemporaryDir dir;
        PaneroOperationJournal journal(dir.filePath(QStringLiteral("state/operations.jsonl")));
        const QUrl dest = QUrl::fromLocalFile(dir.filePath(QStringLiteral("dest")));
        const QString a = journal.begin(QStringLiteral("copy"), {QUrl::fromLocalFile(QStringLiteral("/src/a.txt"))}, dest);
        const QString b = journal.begin(QStringLiteral("move"), {QUrl::fromLocalFile(QStringLiteral("/src/b"))}, dest);
        journal.end(a, QStringLiteral("done"));
        journal.flush();

        const QList<PaneroJournalEntry> open = journal.interrupted();
        QCOMPARE(open.size(), 1);
        QCOMPARE(open.first().id, b);
        QCOMPARE(open.first().type, QStringLiteral("move"));
        QCOMPARE(open.first().destination, dest);
        QCOMPARE(open.first().sources, QList<QUrl>{QUrl::fromLocalFile(QStringLiteral("/src/b"))});
        QVERIFY(open.first().started.secsTo(QDateTime::currentDateTime()) < 60);

#ifndef Q_OS_WIN // (its rights are those of the folder, the profile of the user)
        // only the owner reads it
        QCOMPARE(QFile(journal.path()).permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther), QFileDevice::Permissions());
#endif
    }

    void noPasswordsStored()
    {
        QTemporaryDir dir;
        PaneroOperationJournal journal(dir.filePath(QStringLiteral("operations.jsonl")));
        journal.begin(QStringLiteral("copy"), {QUrl(QStringLiteral("sftp://user:secret@host/x"))}, QUrl(QStringLiteral("ftp://u:pw@host/y/")));
        journal.flush();
        QFile f(journal.path());
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray text = f.readAll();
        QVERIFY(!text.contains("secret"));
        QVERIFY(!text.contains(":pw@"));
        QVERIFY(text.contains("sftp://user@host/x"));
    }

    void cutOffLineSkipped()
    {
        QTemporaryDir dir;
        PaneroOperationJournal journal(dir.filePath(QStringLiteral("operations.jsonl")));
        const QString a = journal.begin(QStringLiteral("copy"), {}, QUrl::fromLocalFile(QStringLiteral("/d")));
        journal.flush();
        QFile f(journal.path());
        QVERIFY(f.open(QIODevice::Append));
        f.write("{\"id\":\"zz\",\"event\":\"beg"); // the crash came while writing
        f.close();
        const QList<PaneroJournalEntry> open = journal.interrupted();
        QCOMPARE(open.size(), 1);
        QCOMPARE(open.first().id, a);
    }

    void compactKeepsOnlyOpen()
    {
        QTemporaryDir dir;
        PaneroOperationJournal journal(dir.filePath(QStringLiteral("operations.jsonl")));
        for (int i = 0; i < 5; ++i)
            journal.end(journal.begin(QStringLiteral("copy"), {}, QUrl::fromLocalFile(QStringLiteral("/d"))), QStringLiteral("done"));
        const QString open = journal.begin(QStringLiteral("pack"), {}, QUrl::fromLocalFile(QStringLiteral("/d/a.zip")));
        journal.flush();
        journal.compact(journal.interrupted());
        QFile f(journal.path());
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll().count('\n'), 1);
        f.close(); // (Windows replaces no open file)
        QCOMPARE(journal.interrupted().size(), 1);
        QCOMPARE(journal.interrupted().first().id, open);
        journal.end(open, QStringLiteral("resolved"));
        journal.flush();
        journal.compact(journal.interrupted());
        QCOMPARE(QFileInfo(journal.path()).size(), 0);
    }

    void partialFilesOfACopy()
    {
        QTemporaryDir dir;
        USES_RECYCLE_BIN(dir.path());
        const QString dest = dir.filePath(QStringLiteral("dest"));
        writeFile(dest + QStringLiteral("/done.txt"));
        writeFile(dest + QStringLiteral("/big.iso.part"));
        writeFile(dest + QStringLiteral("/folder/sub/file.bin.part"));
        writeFile(dest + QStringLiteral("/folder/complete.bin"));
        writeFile(dest + QStringLiteral("/download.zip.part")); // not one of the copied items
        writeFile(dest + QStringLiteral("/folder/old.bin.part"));
        makeOld(dest + QStringLiteral("/folder/old.bin.part")); // older than the operation

        PaneroJournalEntry e;
        e.type = QStringLiteral("copy");
        e.started = QDateTime::currentDateTime().addSecs(-5);
        e.destination = QUrl::fromLocalFile(dest);
        for (const char *name : {"done.txt", "big.iso", "folder"})
            e.sources.append(QUrl::fromLocalFile(QStringLiteral("/src/") + QLatin1String(name)));
        QCOMPARE(sorted(PaneroOperationJournal::partialFiles(e)),
                 sorted({dest + QStringLiteral("/big.iso.part"), dest + QStringLiteral("/folder/sub/file.bin.part")}));

        QVERIFY(PaneroOperationJournal::removePartialFiles(e, PaneroOperationJournal::partialFiles(e)));
        QVERIFY(!QFile::exists(dest + QStringLiteral("/big.iso.part")));
        QCOMPARE(inTrash(dir.path(), QStringLiteral("big.iso.part")), 1); // nothing is deleted for good
        QVERIFY(QFile::exists(dest + QStringLiteral("/download.zip.part")));
        QVERIFY(QFile::exists(dest + QStringLiteral("/folder/old.bin.part")));
        QVERIFY(QFile::exists(dest + QStringLiteral("/folder/complete.bin")));
        QVERIFY(QFile::exists(dest + QStringLiteral("/done.txt")));
    }

    void cutOffCopies()
    {
        // KIO writes a local copy under its final name: a killed copy leaves a shorter file
        QTemporaryDir dir;
        USES_RECYCLE_BIN(dir.path());
        const QString src = dir.filePath(QStringLiteral("src"));
        const QString dest = dir.filePath(QStringLiteral("dest"));
        writeFile(src + QStringLiteral("/big/one.bin"), QByteArray(4000, 'a'));
        writeFile(src + QStringLiteral("/big/two.bin"), QByteArray(4000, 'b'));
        writeFile(src + QStringLiteral("/big/three.bin"), QByteArray(4000, 'c'));
        writeFile(src + QStringLiteral("/single.bin"), QByteArray(4000, 'd'));
        writeFile(dest + QStringLiteral("/big/one.bin"), QByteArray(4000, 'a')); // finished
        writeFile(dest + QStringLiteral("/big/two.bin"), QByteArray(1500, 'b')); // cut off
        writeFile(dest + QStringLiteral("/big/three.bin"), QByteArray(10, 'x')); // older, someone else's
        makeOld(dest + QStringLiteral("/big/three.bin"));
        writeFile(dest + QStringLiteral("/single.bin"), QByteArray(100, 'd')); // cut off

        PaneroJournalEntry e;
        e.type = QStringLiteral("copy");
        e.started = QDateTime::currentDateTime().addSecs(-5);
        e.destination = QUrl::fromLocalFile(dest);
        e.sources = {QUrl::fromLocalFile(src + QStringLiteral("/big")), QUrl::fromLocalFile(src + QStringLiteral("/single.bin"))};
        const QStringList found = PaneroOperationJournal::partialFiles(e);
        QCOMPARE(sorted(found), sorted({dest + QStringLiteral("/big/two.bin"), dest + QStringLiteral("/single.bin")}));
        QVERIFY(PaneroOperationJournal::isUnfinishedCopy(QFileInfo(src + QStringLiteral("/big/two.bin")),
                                                          QFileInfo(dest + QStringLiteral("/big/two.bin")), e.started));
        QVERIFY(!PaneroOperationJournal::isUnfinishedCopy(QFileInfo(src + QStringLiteral("/big/one.bin")),
                                                           QFileInfo(dest + QStringLiteral("/big/one.bin")), e.started));
        QVERIFY(!PaneroOperationJournal::isUnfinishedCopy(QFileInfo(src + QStringLiteral("/big/three.bin")),
                                                           QFileInfo(dest + QStringLiteral("/big/three.bin")), e.started));

        QVERIFY(PaneroOperationJournal::removePartialFiles(e, found));
        QVERIFY(!QFile::exists(dest + QStringLiteral("/big/two.bin")));
        QVERIFY(!QFile::exists(dest + QStringLiteral("/single.bin")));
        QVERIFY(QFile::exists(dest + QStringLiteral("/big/one.bin")));
        QVERIFY(QFile::exists(dest + QStringLiteral("/big/three.bin")));

        QCOMPARE(inTrash(dir.path(), QStringLiteral("two.bin")), 1);

        // one file copied to a new name, cut off
        const QString renamed = dir.filePath(QStringLiteral("renamed.bin"));
        writeFile(renamed, QByteArray(7, 'd'));
        PaneroJournalEntry one = e;
        one.sources = {QUrl::fromLocalFile(src + QStringLiteral("/single.bin"))};
        one.destination = QUrl::fromLocalFile(renamed);
        QCOMPARE(PaneroOperationJournal::partialFiles(one), QStringList{renamed});
    }

    void partialFilesOfACopyToANewName()
    {
        QTemporaryDir dir;
        PaneroJournalEntry e;
        e.type = QStringLiteral("copy");
        e.started = QDateTime::currentDateTime().addSecs(-5);
        e.sources = {QUrl::fromLocalFile(QStringLiteral("/src/a.txt"))};
        e.destination = QUrl::fromLocalFile(dir.filePath(QStringLiteral("renamed.txt")));
        writeFile(dir.filePath(QStringLiteral("renamed.txt.part")));
        QCOMPARE(PaneroOperationJournal::partialFiles(e), QStringList{dir.filePath(QStringLiteral("renamed.txt.part"))});
    }

    void partialFilesOfAPacking()
    {
        QTemporaryDir dir;
        writeFile(dir.filePath(QStringLiteral(".panero-pack-AbC123/a.zip")));
        writeFile(dir.filePath(QStringLiteral("other.zip")));
        PaneroJournalEntry e;
        e.type = QStringLiteral("pack");
        e.started = QDateTime::currentDateTime();
        e.destination = QUrl::fromLocalFile(dir.filePath(QStringLiteral("a.zip")));
        const QStringList found = PaneroOperationJournal::partialFiles(e);
        QCOMPARE(found, QStringList{dir.filePath(QStringLiteral(".panero-pack-AbC123"))});
        QVERIFY(PaneroOperationJournal::removePartialFiles(e, found));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral(".panero-pack-AbC123"))));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("other.zip"))));
    }

    // Two Paneros: the work folder of one that still packs or extracts is not a leftover
    void workFoldersOfALivingPanero()
    {
        QTemporaryDir dir;
        QProcess gone;
#ifdef Q_OS_WIN
        gone.start(QStringLiteral("cmd"), {QStringLiteral("/c"), QStringLiteral("exit")});
#else
        gone.start(QStringLiteral("true"), QStringList());
#endif
        QVERIFY(gone.waitForStarted());
        const qint64 dead = gone.processId();
        QVERIFY(gone.waitForFinished());
        const QString mine = QStringLiteral(".panero-%1-") + QString::number(QCoreApplication::applicationPid()) + QStringLiteral("-abc");
        const QString left = QStringLiteral(".panero-%1-") + QString::number(dead) + QStringLiteral("-abc");
        for (const char *what : {"pack", "extract"}) {
            QVERIFY(QDir().mkpath(dir.filePath(mine.arg(QLatin1String(what)))));
            QVERIFY(QDir().mkpath(dir.filePath(left.arg(QLatin1String(what)))));
        }
        PaneroJournalEntry e;
        e.started = QDateTime::currentDateTime();
        e.type = QStringLiteral("pack");
        e.destination = QUrl::fromLocalFile(dir.filePath(QStringLiteral("a.zip")));
        QCOMPARE(PaneroOperationJournal::partialFiles(e), QStringList{dir.filePath(left.arg(QStringLiteral("pack")))});
        e.type = QStringLiteral("unpack");
        e.destination = QUrl::fromLocalFile(dir.path());
        QCOMPARE(PaneroOperationJournal::partialFiles(e), QStringList{dir.filePath(left.arg(QStringLiteral("extract")))});
        QVERIFY(PaneroOperationJournal::removePartialFiles(e, {dir.filePath(left.arg(QStringLiteral("extract")))}));
        QVERIFY(!QFileInfo::exists(dir.filePath(left.arg(QStringLiteral("extract")))));
        QVERIFY(QFileInfo::exists(dir.filePath(mine.arg(QStringLiteral("extract")))));
    }

    // review 1-5: what somebody has edited after the crash is not a partial file
    void editedCopiesStay_data()
    {
        QTest::addColumn<QByteArray>("copy");
        QTest::addColumn<bool>("partial");
        const QByteArray source = QByteArray(100000, 'a') + QByteArray(100000, 'b');
        QTest::newRow("cut off") << source.left(150000) << true;
        QTest::newRow("cut off before the first block") << QByteArray("") << true;
        QTest::newRow("edited, longer") << source + "more" << false;
        QTest::newRow("edited, shorter") << source.left(90000) + "edited" << false;
        QTest::newRow("edited, as long") << source.left(199994) + "edited" << false;
        QTest::newRow("another text") << QByteArray("my own notes") << false;
        QTest::newRow("finished") << source << false;
    }
    void editedCopiesStay()
    {
        QFETCH(QByteArray, copy);
        QFETCH(bool, partial);
        QTemporaryDir dir;
        USES_RECYCLE_BIN(dir.path());
        const QByteArray source = QByteArray(100000, 'a') + QByteArray(100000, 'b');
        const QString there = dir.filePath(QStringLiteral("dest/report.txt"));
        writeFile(dir.filePath(QStringLiteral("src/report.txt")), source);
        writeFile(there, copy);
        PaneroJournalEntry e;
        e.type = QStringLiteral("copy");
        e.started = QDateTime::currentDateTime().addSecs(-5);
        e.destination = QUrl::fromLocalFile(dir.filePath(QStringLiteral("dest/")));
        e.sources = {QUrl::fromLocalFile(dir.filePath(QStringLiteral("src/report.txt")))};
        QCOMPARE(PaneroOperationJournal::partialFiles(e).size(), partial ? 1 : 0);
        // the list of the question may be old: it is looked at again
        QVERIFY(PaneroOperationJournal::removePartialFiles(e, {there}));
        QCOMPARE(QFile::exists(there), !partial);
        if (!partial) {
            QFile f(there);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(f.readAll(), copy);
        }
    }

    void finishedMoveStays()
    {
        // the question is open, another Panero ends the move: the source is gone
        QTemporaryDir dir;
        const QString there = dir.filePath(QStringLiteral("dest/clip.mkv"));
        const QString source = dir.filePath(QStringLiteral("src/clip.mkv"));
        writeFile(source, QByteArray(5000, 'v'));
        writeFile(there, QByteArray(2000, 'v'));
        PaneroJournalEntry e;
        e.type = QStringLiteral("move");
        e.started = QDateTime::currentDateTime().addSecs(-5);
        e.destination = QUrl::fromLocalFile(dir.filePath(QStringLiteral("dest")));
        e.sources = {QUrl::fromLocalFile(source)};
        const QStringList found = PaneroOperationJournal::partialFiles(e);
        QCOMPARE(found, QStringList{there});
        writeFile(there, QByteArray(5000, 'v'));
        QVERIFY(QFile::remove(source));
        QVERIFY(PaneroOperationJournal::removePartialFiles(e, found));
        QVERIFY(QFile::exists(there));
    }

    void folderUnderANewName()
    {
        QTemporaryDir dir;
        writeFile(dir.filePath(QStringLiteral("Fotos/a.jpg")));
        writeFile(dir.filePath(QStringLiteral("Fotos/b.jpg")));
        PaneroJournalEntry e;
        e.type = QStringLiteral("copy");
        e.started = QDateTime::currentDateTime().addSecs(-5);
        e.sources = {QUrl::fromLocalFile(dir.filePath(QStringLiteral("Fotos")))};
        e.destination = QUrl::fromLocalFile(dir.filePath(QStringLiteral("Fotos 2025")));
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("Fotos 2025"))));
        QVERIFY(!PaneroOperationJournal::isNewName(e)); // empty: made for the copy, it goes inside
        writeFile(dir.filePath(QStringLiteral("Fotos 2025/a.jpg")));
        QVERIFY(PaneroOperationJournal::isNewName(e));
        writeFile(dir.filePath(QStringLiteral("Fotos 2025/other.txt")));
        QVERIFY(!PaneroOperationJournal::isNewName(e));
        QVERIFY(QFile::remove(dir.filePath(QStringLiteral("Fotos 2025/other.txt"))));
        writeFile(dir.filePath(QStringLiteral("Fotos 2025/Fotos/a.jpg")));
        QVERIFY(!PaneroOperationJournal::isNewName(e));
    }

    // Another Panero that still copies: not interrupted, and its line stays in the file
    void operationOfAnotherPanero()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("operations.jsonl"));
        QProcess other;
#ifdef Q_OS_WIN
        other.start(QStringLiteral("cmd"), QStringList()); // (waits for its input)
#else
        other.start(QStringLiteral("sleep"), {QStringLiteral("30")});
#endif
        QVERIFY(other.waitForStarted());
        const QString mark = PaneroOperationJournal::processMark(other.processId());
        QVERIFY(!mark.isEmpty());
        auto line = [](const char *id, const QString &process) {
            return QStringLiteral("{\"id\":\"%1\",\"event\":\"begin\",\"type\":\"move\",\"sources\":[\"file:///a\"],\"destination\":\"file:///b\","
                                  "\"process\":\"%2\",\"time\":\"2026-12-24T05:00:00Z\"}\n")
                .arg(QLatin1String(id), process)
                .toUtf8();
        };
        writeFile(path, line("runs", mark) + line("dead", QStringLiteral("%1-1").arg(other.processId())) + line("old", QString()));
        PaneroOperationJournal journal(path);
        QSignalSpy found(&journal, &PaneroOperationJournal::interruptedFound);
        journal.checkAtStart();
        QVERIFY(found.wait(5000));
        QStringList ids;
        for (const PaneroJournalEntry &e : journal.pending())
            ids << e.id;
        QCOMPARE(sorted(ids), QStringList({QStringLiteral("dead"), QStringLiteral("old")}));
        QCOMPARE(journal.interrupted().size(), 3); // the one that runs will write its end
        other.kill();
        other.waitForFinished();
        QVERIFY(!PaneroOperationJournal::stillRuns(journal.interrupted().first()));
    }

    void hiddenNamesOfMultiRename_data()
    {
        QTest::addColumn<QStringList>("there"); // what a killed Panero left: name=content
        QTest::addColumn<QStringList>("then");
        const QString hidden = QStringLiteral(".panero-rename-1-0");
        QTest::newRow("a was hidden, b still is b") << QStringList {hidden + QStringLiteral("=A"), QStringLiteral("b=B")}
                                                    << QStringList {QStringLiteral("a=A"), QStringLiteral("b=B")};
        QTest::newRow("b is called a already") << QStringList {hidden + QStringLiteral("=A"), QStringLiteral("a=B")}
                                               << QStringList {QStringLiteral("a=B"), QStringLiteral("b=A")};
        QTest::newRow("both names are taken") << QStringList {hidden + QStringLiteral("=A"), QStringLiteral("a=1"), QStringLiteral("b=2")}
                                              << QStringList {QStringLiteral("a (1)=A"), QStringLiteral("a=1"), QStringLiteral("b=2")};
        QTest::newRow("it had finished") << QStringList {QStringLiteral("a=B"), QStringLiteral("b=A")} << QStringList {QStringLiteral("a=B"), QStringLiteral("b=A")};
    }

    void hiddenNamesOfMultiRename()
    {
        // review 1-22: a crash in the middle of a <-> b left a hidden file nobody knew of
        QFETCH(QStringList, there);
        QFETCH(QStringList, then);
        QTemporaryDir dir;
        const auto url = [&dir](const QString &name) { return QUrl::fromLocalFile(dir.filePath(QStringLiteral("f/") + name)); };
        for (const QString &file : there)
            writeFile(url(file.section(QLatin1Char('='), 0, 0)).toLocalFile(), file.section(QLatin1Char('='), 1).toUtf8());
        PaneroJournalEntry entry;
        const QString path = dir.filePath(QStringLiteral("state/operations.jsonl"));
        {
            PaneroOperationJournal journal(path);
            journal.begin(QStringLiteral("rename"), {url(QStringLiteral("a")), url(QStringLiteral(".panero-rename-1-0")), url(QStringLiteral("b"))}, url(QString()));
            journal.flush();
            entry = journal.interrupted().value(0);
        }
        // the Panero that began it is gone
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QByteArray text = file.readAll();
        text.replace(entry.process.toUtf8(), "1-1");
        file.resize(0);
        file.seek(0);
        file.write(text);
        file.close();
        PaneroOperationJournal journal(path);
        QSignalSpy found(&journal, &PaneroOperationJournal::interruptedFound);
        journal.checkAtStart();
        QVERIFY(found.wait(5000));
        QCOMPARE(journal.pending().size(), 0); // nothing to ask about
        journal.flush();
        QCOMPARE(journal.interrupted().size(), 0);
        QStringList now;
        for (const QFileInfo &info : QDir(dir.filePath(QStringLiteral("f"))).entryInfoList(QDir::Files | QDir::Hidden)) {
            QFile one(info.filePath());
            QVERIFY(one.open(QIODevice::ReadOnly));
            now << info.fileName() + QLatin1Char('=') + QString::fromUtf8(one.readAll());
        }
        QCOMPARE(sorted(now), sorted(then));
    }

    void remoteDestinationNotScanned()
    {
        PaneroJournalEntry e;
        e.type = QStringLiteral("copy");
        e.destination = QUrl(QStringLiteral("sftp://host/dest/"));
        QVERIFY(PaneroOperationJournal::partialFiles(e).isEmpty());
    }
};

QTEST_GUILESS_MAIN(PaneroOpJournalTest)
#include "paneroopjournaltest.moc"

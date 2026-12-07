/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The operations journal (Phase 25A, D-057 C1): beginnings without an end are
// interrupted operations, a line cut off by a crash is skipped, compact() keeps only
// what is still open, and partialFiles() finds exactly what an interrupted copy or
// packing left behind (never an older ".part" file of someone else).

#include "paneroopjournal.h"

#include <QDir>
#include <QFile>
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

private Q_SLOTS:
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

        // only the owner reads it
        QCOMPARE(QFile(journal.path()).permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther), QFileDevice::Permissions());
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

        QVERIFY(PaneroOperationJournal::removePartialFiles(PaneroOperationJournal::partialFiles(e)));
        QVERIFY(!QFile::exists(dest + QStringLiteral("/big.iso.part")));
        QVERIFY(QFile::exists(dest + QStringLiteral("/download.zip.part")));
        QVERIFY(QFile::exists(dest + QStringLiteral("/folder/old.bin.part")));
        QVERIFY(QFile::exists(dest + QStringLiteral("/folder/complete.bin")));
        QVERIFY(QFile::exists(dest + QStringLiteral("/done.txt")));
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
        QVERIFY(PaneroOperationJournal::removePartialFiles(found));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral(".panero-pack-AbC123"))));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("other.zip"))));
    }

    void removeRefusesOtherFiles()
    {
        QTemporaryDir dir;
        writeFile(dir.filePath(QStringLiteral("keep.txt")));
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("folder"))));
        QVERIFY(!PaneroOperationJournal::removePartialFiles({dir.filePath(QStringLiteral("keep.txt")), dir.filePath(QStringLiteral("folder"))}));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("keep.txt"))));
        QVERIFY(QFileInfo(dir.filePath(QStringLiteral("folder"))).isDir());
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

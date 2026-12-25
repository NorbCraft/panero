/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerodesktopindex.h"
#include "panerosearch.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <atomic>
#include <cstdio>

class PaneroSearchTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString path(const QString &name) const
    {
        return m_dir.filePath(name);
    }
    void write(const QString &name, const QByteArray &data, const QDateTime &modified = QDateTime())
    {
        const QString file = path(name);
        QDir().mkpath(QFileInfo(file).path());
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(data), qint64(data.size()));
        f.close();
        if (modified.isValid()) {
            QVERIFY(f.open(QIODevice::ReadWrite));
            QVERIFY(f.setFileTime(modified, QFileDevice::FileModificationTime));
        }
    }
    /// The hits of @p query, below the test folder, sorted.
    QStringList hits(PaneroSearch::Query query, PaneroSearch::Result *result = nullptr)
    {
        if (query.roots.isEmpty())
            query.roots << m_dir.path();
        if (!query.skip) {
            const QString cloud = path(QStringLiteral("Cloud"));
            query.skip = [cloud](const QString &folder) { return folder == cloud; };
        }
        QStringList list;
        const PaneroSearch::Result r = PaneroSearch::run(query, nullptr, [&](const QList<PaneroSearch::Hit> &batch) {
            for (const PaneroSearch::Hit &hit : batch)
                list << hit.path.mid(m_dir.path().size() + 1) + (hit.isDir ? QStringLiteral("/") : QString());
        }, {});
        if (result)
            *result = r;
        list.sort();
        return list;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        write(QStringLiteral("Notes/holiday-plan.txt"), "Beach trip in 2025.\nBring sun cream.\n");
        write(QStringLiteral("Notes/recipe.md"), "# Apple pie\n");
        write(QStringLiteral("Notes/report.pdf"), "%PDF-1.4 (not read here: the test's documentText answers)");
        write(QStringLiteral("Photos/holiday 2025.jpg"), QByteArray(1000, 'j'), QDateTime::currentDateTime().addDays(-2));
        write(QStringLiteral("Photos/old.png"), QByteArray(500, 'p'), QDateTime(QDate(2020, 5, 1), QTime(12, 0)));
        write(QStringLiteral("Big/movie.mp4"), QByteArray(2 * 1024 * 1024, 'm'));
        write(QStringLiteral(".hidden/holiday-old.txt"), "old");
        write(QStringLiteral("Cloud/holiday.txt"), "never read");
        QVERIFY(QDir().mkpath(path(QStringLiteral("Holiday Pictures"))));
    }

    void wordsAndNames()
    {
        QCOMPARE(PaneroSearch::words(QStringLiteral("  Holiday   2025 ")), (QStringList{QStringLiteral("holiday"), QStringLiteral("2025")}));
        QVERIFY(PaneroSearch::nameMatches(QStringLiteral("Holiday 2025.jpg"), {QStringLiteral("holiday"), QStringLiteral("2025")}));
        QVERIFY(!PaneroSearch::nameMatches(QStringLiteral("Holiday 2025.jpg"), {QStringLiteral("holiday"), QStringLiteral("x")}));
        QVERIFY(PaneroSearch::nameMatches(QStringLiteral("Holiday 2025.JPG"), {QStringLiteral("*.jpg")}));
        QVERIFY(!PaneroSearch::nameMatches(QStringLiteral("Holiday 2025.jpg"), {QStringLiteral("*.png")}));
        QVERIFY(PaneroSearch::nameMatches(QStringLiteral("a.txt"), {}));
    }

    void kinds()
    {
        QCOMPARE(PaneroSearch::kindOf(QStringLiteral("a.JPG")), int(PaneroSearch::Photos));
        QCOMPARE(PaneroSearch::kindOf(QStringLiteral("a.pdf")), int(PaneroSearch::Documents));
        QCOMPARE(PaneroSearch::kindOf(QStringLiteral("a.flac")), int(PaneroSearch::Music));
        QCOMPARE(PaneroSearch::kindOf(QStringLiteral("a.mkv")), int(PaneroSearch::Videos));
        QCOMPARE(PaneroSearch::kindOf(QStringLiteral("a.tar.gz")), int(PaneroSearch::Archives));
        QCOMPARE(PaneroSearch::kindOf(QStringLiteral("README")), int(PaneroSearch::AnyKind));
        QVERIFY(PaneroSearch::hasText(QStringLiteral("notes.md")));
        QVERIFY(PaneroSearch::hasText(QStringLiteral("a.docx")));
        QVERIFY(!PaneroSearch::hasText(QStringLiteral("a.jpg")));
    }

    void byName()
    {
        PaneroSearch::Query query;
        query.words = QStringLiteral("holiday");
        PaneroSearch::Result result;
        QCOMPARE(hits(query, &result), (QStringList{QStringLiteral("Holiday Pictures/"), QStringLiteral("Notes/holiday-plan.txt"), QStringLiteral("Photos/holiday 2025.jpg")}));
        QCOMPARE(result.skipped, 1); // Cloud
        QCOMPARE(result.read, qint64(0));
        query.hidden = true;
        QVERIFY(hits(query).contains(QStringLiteral(".hidden/holiday-old.txt")));
        query.hidden = false;
        query.subfolders = false;
        QCOMPARE(hits(query), QStringList{QStringLiteral("Holiday Pictures/")});
        query.subfolders = true;
        query.words = QStringLiteral("*.JPG");
        QCOMPARE(hits(query), QStringList{QStringLiteral("Photos/holiday 2025.jpg")});
    }

    void byChips()
    {
        PaneroSearch::Query query;
        query.kinds = PaneroSearch::Photos;
        QCOMPARE(hits(query), (QStringList{QStringLiteral("Photos/holiday 2025.jpg"), QStringLiteral("Photos/old.png")}));
        query.since = QDateTime(QDate(2024, 1, 1), QTime(0, 0));
        QCOMPARE(hits(query), QStringList{QStringLiteral("Photos/holiday 2025.jpg")});
        query = PaneroSearch::Query();
        query.minSize = 1024 * 1024;
        QCOMPARE(hits(query), QStringList{QStringLiteral("Big/movie.mp4")});
        query.words = QStringLiteral("holiday"); // a chip and words: both
        QCOMPARE(hits(query), QStringList());
        query = PaneroSearch::Query();
        query.kinds = PaneroSearch::Documents | PaneroSearch::Videos;
        query.words = QStringLiteral("o"); // folders are no hits while a chip is on
        QCOMPARE(hits(query), (QStringList{QStringLiteral("Big/movie.mp4"), QStringLiteral("Notes/holiday-plan.txt"), QStringLiteral("Notes/report.pdf")}));
    }

    void insideDocuments()
    {
        PaneroSearch::Query query;
        query.insideDocuments = true;
        query.documentText = [](const QString &path) {
            return path.endsWith(QLatin1String("report.pdf")) ? QStringLiteral("Quarterly Results") : QString();
        };
        query.words = QStringLiteral("beach 2025");
        PaneroSearch::Result result;
        QCOMPARE(hits(query, &result), QStringList{QStringLiteral("Notes/holiday-plan.txt")});
        QVERIFY(result.read >= 3); // the two text files and the PDF
        query.words = QStringLiteral("apple");
        QCOMPARE(hits(query), QStringList{QStringLiteral("Notes/recipe.md")});
        query.words = QStringLiteral("quarterly");
        QCOMPARE(hits(query), QStringList{QStringLiteral("Notes/report.pdf")});
        query.words = QStringLiteral("holiday"); // the name still counts
        QCOMPARE(hits(query).size(), 3);
        // what the desktop's index names is not read again; what it leaves out is (8-6)
        query.words = QStringLiteral("quarterly");
        hits(query, &result);
        const qint64 all = result.read;
        write(QStringLiteral("Elsewhere/quarterly-notes.txt.bak"), "x");
        write(QStringLiteral("Elsewhere/summary.txt"), "The quarterly plan");
        query.indexed = {path(QStringLiteral("Notes/report.pdf"))};
        QCOMPARE(hits(query, &result), (QStringList{QStringLiteral("Elsewhere/quarterly-notes.txt.bak"), QStringLiteral("Elsewhere/summary.txt"), QStringLiteral("Notes/report.pdf")}));
        QCOMPARE(result.read, all); // summary.txt more, report.pdf less
        QVERIFY(QDir(path(QStringLiteral("Elsewhere"))).removeRecursively());
    }

    void indexCursor()
    {
        // two rows of one column as Tracker's D-Bus endpoint writes them
        QByteArray data;
        const auto row = [&data](const QByteArray &value) {
            const qint32 n = 1, type = 1, end = qint32(value.size());
            data.append(reinterpret_cast<const char *>(&n), 4);
            data.append(reinterpret_cast<const char *>(&type), 4);
            data.append(reinterpret_cast<const char *>(&end), 4);
            data.append(value);
            data.append('\0');
        };
        row("file:///home/a/Documents/plan%20one.txt");
        row("file:///home/a/Documents/r%C3%A9sum%C3%A9.pdf");
        bool ok = false;
        const QList<QStringList> rows = PaneroDesktopIndex::parseCursor(data, 1, &ok);
        QVERIFY(ok);
        QCOMPARE(rows.size(), 2);
        QCOMPARE(QUrl(rows.at(1).at(0)).toLocalFile(), QStringLiteral("/home/a/Documents/résumé.pdf"));
        PaneroDesktopIndex::parseCursor(data.left(data.size() - 3), 1, &ok);
        QVERIFY(!ok);
        PaneroDesktopIndex::parseCursor(data, 2, &ok);
        QVERIFY(!ok);
        PaneroDesktopIndex::parseCursor(QByteArray(), 1, &ok);
        QVERIFY(ok); // no rows
    }

    /// With dev/scripts/search-index-test.sh only: a private LocalSearch (Tracker 3)
    /// indexes a throwaway HOME, and the index is asked here.
    void indexProbe()
    {
        const QString folder = qEnvironmentVariable("PANERO_INDEX_PROBE");
        if (folder.isEmpty())
            QSKIP("needs a private index (dev/scripts/search-index-test.sh)");
        const QString service = PaneroDesktopIndex::service();
        printf("index service=%s\n", qPrintable(service));
        const QStringList covered = PaneroDesktopIndex::coveredFolders({QDir::homePath()});
        printf("index covered=%s\n", qPrintable(covered.join(QLatin1Char('|'))));
        bool ok = false;
        QStringList found = PaneroDesktopIndex::documents({folder}, PaneroSearch::words(qEnvironmentVariable("PANERO_INDEX_WORDS")), &ok).values();
        found.sort();
        printf("index ok=%d found=%s\n", ok ? 1 : 0, qPrintable(found.join(QLatin1Char('|'))));
        fflush(stdout);
        QVERIFY(!service.isEmpty());
    }

    /// With dev/scripts/search-index-test.sh only: the whole search, as Find does it with that index.
    void indexedSearch()
    {
        const QString folder = qEnvironmentVariable("PANERO_INDEX_PROBE");
        if (folder.isEmpty())
            QSKIP("needs a private index (dev/scripts/search-index-test.sh)");
        PaneroSearch::Query query;
        query.roots = QStringList{folder};
        query.insideDocuments = true;
        query.words = qEnvironmentVariable("PANERO_INDEX_WORDS");
        bool ok = false;
        query.indexed = PaneroDesktopIndex::documents(PaneroDesktopIndex::coveredFolders(query.roots), PaneroSearch::words(query.words), &ok);
        QVERIFY(ok);
        const PaneroSearch::Result result = PaneroSearch::run(query, nullptr, nullptr, nullptr);
        printf("found %d (%d named by the index)\n", int(result.found), query.indexed.size());
        fflush(stdout);
    }

    void emptyAndStop()
    {
        PaneroSearch::Query query;
        QVERIFY(query.isEmpty());
        query.words = QStringLiteral("   ");
        QVERIFY(query.isEmpty());
        QCOMPARE(hits(query), QStringList());
        query.words = QStringLiteral("holiday");
        query.roots << m_dir.path();
        std::atomic<bool> stop(true);
        const PaneroSearch::Result result = PaneroSearch::run(query, &stop, {}, {});
        QVERIFY(result.stopped);
        QCOMPARE(result.found, qint64(0));
    }
};

QTEST_GUILESS_MAIN(PaneroSearchTest)

#include "panerosearchtest.moc"

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerogiolisting.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>

class PaneroGioListingTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void phoneLine()
    {
        // a phone (gvfs mtp): no owner, no rights, only the time it was changed
        PaneroGioListing::Entry e;
        QVERIFY(PaneroGioListing::parseLine(
            "mtp://vivo_V2515_10AG44133K0055M/Internal%20shared%20storage/DCIM/Camera/IMG_20260921_183855.jpg\t9592970\t(regular)\ttime::modified=1790008735",
            e));
        QCOMPARE(e.name, QStringLiteral("IMG_20260921_183855.jpg"));
        QCOMPARE(e.size, qint64(9592970));
        QVERIFY(!e.isDir);
        QVERIFY(!e.isSymlink);
        QCOMPARE(e.mtime, qint64(1790008735));
        QCOMPARE(e.mode, -1);
        QCOMPARE(e.uid, -1);
    }

    void folderLine()
    {
        PaneroGioListing::Entry e;
        QVERIFY(PaneroGioListing::parseLine("mtp://host/Internal%20shared%20storage/DCIM/Camera\t0\t(directory)\ttime::modified=1797862463", e));
        QCOMPARE(e.name, QStringLiteral("Camera"));
        QVERIFY(e.isDir);
    }

    void localLine()
    {
        PaneroGioListing::Entry e;
        QVERIFY(PaneroGioListing::parseLine("file:///tmp/x/%C3%BCn%C3%AF%20%E2%82%AC.jpg\t2\t(regular)\tstandard::is-symlink=FALSE time::modified=10 "
                                            "time::access=11 time::changed=12 unix::mode=33204 unix::uid=1000 unix::gid=1001",
                                            e));
        QCOMPARE(e.name, QStringLiteral("ünï €.jpg"));
        QCOMPARE(e.mtime, qint64(10));
        QCOMPARE(e.atime, qint64(11));
        QCOMPARE(e.ctime, qint64(12));
        QCOMPARE(e.mode, 33204);
        QCOMPARE(e.uid, 1000);
        QCOMPARE(e.gid, 1001);
    }

    void linkLine()
    {
        PaneroGioListing::Entry e;
        QVERIFY(PaneroGioListing::parseLine("file:///tmp/x/broken\t7\t(symlink)\tstandard::is-symlink=TRUE time::modified=1", e));
        QVERIFY(e.isSymlink);
        QVERIFY(PaneroGioListing::parseLine("file:///tmp/x/link\t3\t(regular)\tstandard::is-symlink=TRUE", e));
        QVERIFY(e.isSymlink);
    }

    void brokenLines()
    {
        PaneroGioListing::Entry e;
        QVERIFY(!PaneroGioListing::parseLine("", e));
        QVERIFY(!PaneroGioListing::parseLine("no tabs here", e));
        QVERIFY(!PaneroGioListing::parseLine("file:///tmp/x/a\tbig\t(regular)", e));
    }

    void listsAFolder()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("gio")).isEmpty())
            QSKIP("the gio program is not installed");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QDir d(dir.path());
        const auto write = [&d](const QString &name, const QByteArray &data) {
            QFile f(d.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(data);
        };
        write(QStringLiteral("a b.txt"), "hello");
        write(QStringLiteral("tab\tname"), "x");
        write(QStringLiteral("ünï €.jpg"), "abc");
        write(QStringLiteral(".hidden"), "a b.txt\n");
        QVERIFY(d.mkdir(QStringLiteral("sub")));
        QVERIFY(QFile::link(QStringLiteral("a b.txt"), d.filePath(QStringLiteral("link"))));

        QVector<PaneroGioListing::Entry> entries;
        QVERIFY(PaneroGioListing::list(dir.path(), entries));
        QMap<QString, PaneroGioListing::Entry> byName;
        for (const auto &e : entries)
            byName.insert(e.name, e);
        QCOMPARE(byName.size(), 6);
        QCOMPARE(byName.value(QStringLiteral("a b.txt")).size, qint64(5));
        QVERIFY(byName.contains(QStringLiteral("tab\tname")));
        QCOMPARE(byName.value(QStringLiteral("ünï €.jpg")).size, qint64(3));
        QVERIFY(byName.contains(QStringLiteral(".hidden")));
        QVERIFY(byName.value(QStringLiteral("sub")).isDir);
        QVERIFY(byName.value(QStringLiteral("link")).isSymlink);
        QVERIFY(S_ISREG(byName.value(QStringLiteral("a b.txt")).mode));
        QVERIFY(byName.value(QStringLiteral("a b.txt")).mtime > 0);

        QVERIFY(!PaneroGioListing::list(d.filePath(QStringLiteral("missing")), entries));
    }
};

QTEST_GUILESS_MAIN(PaneroGioListingTest)

#include "panerogiolistingtest.moc"

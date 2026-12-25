/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/FileSystem/panerotrashfolders.h"
#include "panerospace.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <atomic>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

class PaneroSpaceTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString path(const QString &name) const
    {
        return m_dir.filePath(name);
    }
    void write(const QString &name, int bytes)
    {
        const QString file = path(name);
        QDir().mkpath(QFileInfo(file).path());
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(QByteArray(bytes, 'x')), qint64(bytes));
    }
    static File *child(const Directory *dir, const QString &name)
    {
        for (ConstIterator<File> it = dir->constIterator(); it != dir->end(); ++it) {
            if ((*it)->name() == name)
                return const_cast<File *>(*it);
        }
        return nullptr;
    }
    static Directory *folder(const Directory *dir, const QString &name)
    {
        File *file = child(dir, name);
        return file && file->isDir() ? static_cast<Directory *>(file) : nullptr;
    }
    PaneroSpace::Options cloudSkipped() const
    {
        PaneroSpace::Options options;
        const QString cloud = path(QStringLiteral("Cloud"));
        options.skip = [cloud](const QString &folder) { return folder == cloud ? PaneroSpace::Skip::Cloud : PaneroSpace::Skip::None; };
        return options;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        write(QStringLiteral("a/one.bin"), 100);
        write(QStringLiteral("a/two.bin"), 200);
        write(QStringLiteral("a/b/three.bin"), 1000);
        write(QStringLiteral("top.txt"), 50);
        write(QStringLiteral(".hidden"), 10);
        write(QStringLiteral("Cloud/far.bin"), 5000);
        QVERIFY(QDir().mkpath(path(QStringLiteral("empty"))));
#ifdef Q_OS_UNIX
        // a link is not followed; a second name for the same file counts once
        // (both names in one folder: which of them is met first depends on the disk)
        QVERIFY(QFile::link(path(QStringLiteral("a")), path(QStringLiteral("link-to-a"))));
        QCOMPARE(::link(QFile::encodeName(path(QStringLiteral("a/b/three.bin"))).constData(),
                        QFile::encodeName(path(QStringLiteral("a/b/again.bin"))).constData()),
                 0);
#endif
    }

    /// 1-17: the Trash is one item; its files cannot be moved to the Trash
    void theTrashIsOneItem()
    {
#ifdef Q_OS_WIN
        for (const char *bin : {"C:/$Recycle.Bin", "d:/$RECYCLE.BIN"})
            QVERIFY(PaneroTrashFolders::isTrash(QString::fromLatin1(bin)));
        for (const char *other : {"C:/Data/$Recycle.Bin", "C:/", "C:/$Recycle.Bin2", "C:/Users/me/.Trash"})
            QVERIFY(!PaneroTrashFolders::isTrash(QString::fromLatin1(other)));
        QVERIFY(PaneroTrashFolders::contains(QStringLiteral("C:/$Recycle.Bin/S-1-5-21/$RABC.txt")));
        QSKIP("the Recycle Bin is at the top of a drive: not in a test's folder");
#endif
        QTemporaryDir home;
        const auto put = [&home](const QString &name, int bytes) {
            QDir().mkpath(QFileInfo(home.filePath(name)).path());
            QFile f(home.filePath(name));
            return f.open(QIODevice::WriteOnly) && f.write(QByteArray(bytes, 'x')) == bytes;
        };
        QVERIFY(put(QStringLiteral("data/Trash/files/old.bin"), 700));
        QVERIFY(put(QStringLiteral("data/Trash/files/folder/older.bin"), 50));
        QVERIFY(put(QStringLiteral("data/Trash/info/old.bin.trashinfo"), 8));
        QVERIFY(put(QStringLiteral("drive/.Trash-1000/files/x.bin"), 30));
        QVERIFY(put(QStringLiteral("drive/Trash/mine.bin"), 9)); // only a name
        const QByteArray before = qgetenv("XDG_DATA_HOME");
        qputenv("XDG_DATA_HOME", QFile::encodeName(home.filePath(QStringLiteral("data"))));
        const PaneroSpace::Result result = PaneroSpace::count(home.path(), PaneroSpace::Options(), nullptr, nullptr);
        before.isNull() ? qunsetenv("XDG_DATA_HOME") : qputenv("XDG_DATA_HOME", before);
        QVERIFY(result.root);
        QCOMPARE(result.root->size(), FileSize(797));
        QCOMPARE(result.files, qint64(5));
        const Directory *trash = folder(folder(result.root, QStringLiteral("data")), QStringLiteral("Trash"));
        QVERIFY(trash);
        QCOMPARE(trash->size(), FileSize(758));
        QVERIFY(trash->isEmpty());
        QCOMPARE(result.skipped.value(trash), PaneroSpace::Skip::Trash);
        const Directory *drive = folder(result.root, QStringLiteral("drive"));
        QCOMPARE(result.skipped.value(folder(drive, QStringLiteral(".Trash-1000"))), PaneroSpace::Skip::Trash);
        QVERIFY(!result.skipped.contains(folder(drive, QStringLiteral("Trash"))));
        delete result.root;
    }

    void countsSizes()
    {
        const PaneroSpace::Result result = PaneroSpace::count(m_dir.path(), cloudSkipped(), nullptr, {});
        QVERIFY(result.root);
        QVERIFY(!result.stopped);
        QCOMPARE(result.root->size(), FileSize(1360)); // a (1300), top.txt, .hidden; Cloud not read
        QCOMPARE(result.root->ownSize(), FileSize(60));
        Directory *a = folder(result.root, QStringLiteral("a"));
        QVERIFY(a);
        QCOMPARE(a->size(), FileSize(1300));
        QCOMPARE(a->ownSize(), FileSize(300));
        Directory *b = folder(a, QStringLiteral("b"));
        QVERIFY(b);
        QCOMPARE(b->size(), FileSize(1000));
        File *three = child(b, QStringLiteral("three.bin"));
        QVERIFY(three);
        QCOMPARE(three->fullPath(), path(QStringLiteral("a/b/three.bin")));
        QVERIFY(child(result.root, QStringLiteral(".hidden")));
#ifdef Q_OS_UNIX
        QVERIFY(!child(result.root, QStringLiteral("link-to-a")));
        Directory *empty = folder(result.root, QStringLiteral("empty"));
        QVERIFY(empty);
        QCOMPARE(empty->size(), FileSize(0));
        const File *again = child(b, QStringLiteral("again.bin")); // the same file as three.bin
        QVERIFY(again);
        QCOMPARE(again->size() + three->size(), FileSize(1000));
        QCOMPARE(result.files, qint64(6));
#else
        QCOMPARE(result.files, qint64(5));
#endif
        Directory *cloud = folder(result.root, QStringLiteral("Cloud"));
        QVERIFY(cloud);
        QCOMPARE(result.skipped.value(cloud), PaneroSpace::Skip::Cloud);
        QVERIFY(cloud->isEmpty());
        QCOMPARE(result.skipped.size(), 1);
        delete result.root;
    }

    void countsASkippedFolderWhenAsked()
    {
        PaneroSpace::Result result = PaneroSpace::count(m_dir.path(), cloudSkipped(), nullptr, {});
        QVERIFY(result.root);
        auto *cloud = folder(result.root, QStringLiteral("Cloud"));
        QVERIFY(cloud);
        // asked: the folder alone, without the rule that skipped it
        const PaneroSpace::Result counted = PaneroSpace::count(path(QStringLiteral("Cloud")), PaneroSpace::Options(), nullptr, {});
        QVERIFY(counted.root);
        QCOMPARE(counted.root->size(), FileSize(5000));
        result.skipped.remove(cloud);
        PaneroSpace::replace(cloud, counted.root);
        cloud = folder(result.root, QStringLiteral("Cloud"));
        QCOMPARE(cloud, counted.root);
        QCOMPARE(result.root->size(), FileSize(6360));
        QCOMPARE(result.root->ownSize(), FileSize(60));
        File *far = child(cloud, QStringLiteral("far.bin"));
        QVERIFY(far);
        QCOMPARE(far->fullPath(), path(QStringLiteral("Cloud/far.bin")));
        delete result.root;
    }

    void removesFromTheTree()
    {
        const PaneroSpace::Result result = PaneroSpace::count(m_dir.path(), cloudSkipped(), nullptr, {});
        QVERIFY(result.root);
        Directory *a = folder(result.root, QStringLiteral("a"));
        PaneroSpace::remove(folder(a, QStringLiteral("b")));
        QVERIFY(!folder(a, QStringLiteral("b")));
        QCOMPARE(a->size(), FileSize(300));
        QCOMPARE(a->ownSize(), FileSize(300));
        QCOMPARE(result.root->size(), FileSize(360));
        PaneroSpace::remove(child(result.root, QStringLiteral("top.txt")));
        QCOMPARE(result.root->size(), FileSize(310));
        QCOMPARE(result.root->ownSize(), FileSize(10));
        delete result.root;
    }

    void stops()
    {
        std::atomic<bool> stop(true);
        const PaneroSpace::Result result = PaneroSpace::count(m_dir.path(), PaneroSpace::Options(), &stop, {});
        QVERIFY(result.stopped);
        delete result.root;
    }

    void reportsProgress()
    {
        int calls = 0;
        PaneroSpace::Progress last;
        const PaneroSpace::Result result = PaneroSpace::count(m_dir.path(), cloudSkipped(), nullptr, [&](const PaneroSpace::Progress &p) {
            ++calls;
            last = p;
        });
        QVERIFY(calls > 0);
        QCOMPARE(last.files, result.files);
        QCOMPARE(last.bytes, quint64(1360));
        delete result.root;
    }

    void unreadable()
    {
#ifdef Q_OS_UNIX
        if (::geteuid() == 0)
            QSKIP("root reads every folder");
        write(QStringLiteral("closed/inside.bin"), 70);
        QVERIFY(QFile::setPermissions(path(QStringLiteral("closed")), QFileDevice::Permissions()));
        const PaneroSpace::Result result = PaneroSpace::count(m_dir.path(), cloudSkipped(), nullptr, {});
        QFile::setPermissions(path(QStringLiteral("closed")), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QVERIFY(result.root);
        QCOMPARE(result.unreadable, QStringList{path(QStringLiteral("closed"))});
        QCOMPARE(result.root->size(), FileSize(1360));
        QVERIFY(QDir(path(QStringLiteral("closed"))).removeRecursively());
        delete result.root;
#else
        QSKIP("Linux only");
#endif
    }

    void missingFolder()
    {
        const PaneroSpace::Result result = PaneroSpace::count(path(QStringLiteral("nothing-here")), PaneroSpace::Options(), nullptr, {});
        QVERIFY(!result.root);
        QCOMPARE(result.unreadable.size(), 1);
    }
};

QTEST_GUILESS_MAIN(PaneroSpaceTest)

#include "panerospacetest.moc"

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroduplicates.h"

#include <QDir>
#include <QFile>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

#include <atomic>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

class PaneroDuplicatesTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString path(const QString &name) const
    {
        return m_dir.filePath(name);
    }
    void write(const QString &name, const QByteArray &data)
    {
        const QString file = path(name);
        QDir().mkpath(QFileInfo(file).path());
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(data), qint64(data.size()));
    }
    static QByteArray noise(int bytes, quint32 seed)
    {
        QRandomGenerator random(seed);
        QByteArray data(bytes, Qt::Uninitialized);
        for (int i = 0; i < bytes; ++i)
            data[i] = char(random.bounded(256));
        return data;
    }
    static QStringList names(const PaneroDuplicates::Group &group, const QString &base)
    {
        QStringList list;
        for (const PaneroDuplicates::File &file : group.files)
            list << file.path.mid(base.size() + 1);
        return list;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        const QByteArray big = noise(300 * 1024, 1);
        write(QStringLiteral("a.bin"), big);
        write(QStringLiteral("sub/a copy.bin"), big);
        write(QStringLiteral("sub/deeper/a again.bin"), big);
        // the same first 64 KB, a different end: not the same
        QByteArray other = big;
        other[other.size() - 1] = char(other.at(other.size() - 1) ^ 0x55);
        write(QStringLiteral("sub/almost.bin"), other);
        // the same size, a different start
        write(QStringLiteral("same-size.bin"), noise(300 * 1024, 2));
        // small ones: the first part is the whole file
        write(QStringLiteral("note.txt"), "hello\n");
        write(QStringLiteral("sub/note.txt"), "hello\n");
        write(QStringLiteral("other.txt"), "world\n");
        // empty files are never duplicates
        write(QStringLiteral("empty1"), QByteArray());
        write(QStringLiteral("sub/empty2"), QByteArray());
        // hidden: only when asked
        write(QStringLiteral(".hidden/note.txt"), "hello\n");
        write(QStringLiteral(".note.txt"), "hello\n");
#ifdef Q_OS_UNIX
        // a link and a hard link are not extra copies
        QVERIFY(QFile::link(path(QStringLiteral("a.bin")), path(QStringLiteral("link.bin"))));
        QCOMPARE(::link(QFile::encodeName(path(QStringLiteral("a.bin"))).constData(),
                        QFile::encodeName(path(QStringLiteral("hard.bin"))).constData()),
                 0);
#endif
    }

    /// 1-17: a file in the Trash is no copy; it is gone when the Trash is emptied
    void theTrashIsNoCopy()
    {
#ifdef Q_OS_WIN
        QSKIP("the Recycle Bin is at the top of a drive (panerospacetest looks at its rule)");
#endif
        QTemporaryDir home;
        const auto put = [&home](const QString &name) {
            QDir().mkpath(QFileInfo(home.filePath(name)).path());
            QFile f(home.filePath(name));
            return f.open(QIODevice::WriteOnly) && f.write("photo") == 5;
        };
        QVERIFY(put(QStringLiteral("Documents/photo.jpg")));
        QVERIFY(put(QStringLiteral("data/Trash/files/photo.jpg")));
        QVERIFY(put(QStringLiteral("drive/.Trash-1000/files/photo.jpg")));
        QVERIFY(put(QStringLiteral("drive/.Trash/1000/files/photo.jpg")));
        const QByteArray before = qgetenv("XDG_DATA_HOME");
        qputenv("XDG_DATA_HOME", QFile::encodeName(home.filePath(QStringLiteral("data"))));
        PaneroDuplicates::Options options;
        options.roots = QStringList{home.path()};
        options.hidden = true;
        const PaneroDuplicates::Result result = PaneroDuplicates::find(options, nullptr, nullptr);
        options.roots = QStringList{home.path() + QStringLiteral("/data/Trash/files"), home.path() + QStringLiteral("/drive/.Trash-1000")};
        const PaneroDuplicates::Result inside = PaneroDuplicates::find(options, nullptr, nullptr);
        before.isNull() ? qunsetenv("XDG_DATA_HOME") : qputenv("XDG_DATA_HOME", before);
        QCOMPARE(result.files, 1);
        QVERIFY(result.groups.isEmpty());
        QCOMPARE(inside.files, 0);
    }

    void findsTheGroupsLargestSavingFirst()
    {
        PaneroDuplicates::Options options;
        options.roots << m_dir.path();
        const PaneroDuplicates::Result result = PaneroDuplicates::find(options, nullptr, {});
        QVERIFY(!result.stopped);
        QCOMPARE(result.groups.size(), 2);
        // the big file three times (its hard link counted once: the first name found)
        const PaneroDuplicates::Group &big = result.groups.at(0);
        QCOMPARE(big.size, qint64(300 * 1024));
        QCOMPARE(big.files.size(), 3);
        QCOMPARE(big.saving(), qint64(2 * 300 * 1024));
        const QStringList bigNames = names(big, m_dir.path());
        QVERIFY(bigNames.contains(QStringLiteral("sub/a copy.bin")));
        QVERIFY(bigNames.contains(QStringLiteral("sub/deeper/a again.bin")));
        QVERIFY(bigNames.contains(QStringLiteral("a.bin")) || bigNames.contains(QStringLiteral("hard.bin")));
        QVERIFY(!bigNames.contains(QStringLiteral("link.bin")));
        QVERIFY(!bigNames.contains(QStringLiteral("sub/almost.bin")));
        // the small text file twice, without the hidden copies
        QCOMPARE(names(result.groups.at(1), m_dir.path()), QStringList({QStringLiteral("note.txt"), QStringLiteral("sub/note.txt")}));
    }

    void hiddenWhenAsked()
    {
        PaneroDuplicates::Options options;
        options.roots << m_dir.path();
        options.hidden = true;
        const PaneroDuplicates::Result result = PaneroDuplicates::find(options, nullptr, {});
        QCOMPARE(result.groups.size(), 2);
        QCOMPARE(result.groups.at(1).files.size(), 4);
    }

    void withoutSubfoldersAndSkippedFolders()
    {
        PaneroDuplicates::Options options;
        options.roots << m_dir.path();
        options.recursive = false;
        // the top folder alone: a.bin and its hard link are one file, so no group
        QCOMPARE(PaneroDuplicates::find(options, nullptr, {}).groups.size(), 0);
        // a skipped folder (a cloud mount) and everything below it
        options.recursive = true;
        const QString sub = path(QStringLiteral("sub"));
        QStringList asked;
        options.skip = [sub, &asked](const QString &folder) {
            asked << folder;
            return folder == sub;
        };
        QCOMPARE(PaneroDuplicates::find(options, nullptr, {}).groups.size(), 0);
        // the skipped folder is never listed: nothing below it is even looked at
        QVERIFY(asked.contains(sub));
        QVERIFY(!asked.contains(path(QStringLiteral("sub/deeper"))));
    }

    void nestedRootsCountOnce()
    {
        PaneroDuplicates::Options options;
        options.roots << m_dir.path() << path(QStringLiteral("sub"));
        const PaneroDuplicates::Result result = PaneroDuplicates::find(options, nullptr, {});
        QCOMPARE(result.groups.size(), 2);
        QCOMPARE(result.groups.at(0).files.size(), 3);
    }

    void stopsAndReports()
    {
        PaneroDuplicates::Options options;
        options.roots << m_dir.path();
        std::atomic<bool> stop(false);
        int calls = 0;
        bool compared = false;
        const PaneroDuplicates::Result result = PaneroDuplicates::find(options, &stop, [&](const PaneroDuplicates::Progress &p) {
            ++calls;
            if (p.phase == PaneroDuplicates::Progress::Comparing) {
                compared = true;
                stop = true;
            }
        });
        QVERIFY(calls > 0);
        QVERIFY(compared);
        QVERIFY(result.stopped);
        QVERIFY(result.groups.isEmpty());
    }
};

QTEST_GUILESS_MAIN(PaneroDuplicatesTest)
#include "paneroduplicatestest.moc"

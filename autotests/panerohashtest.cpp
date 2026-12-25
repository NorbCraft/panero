/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Checksums made by Panero itself: Windows has no md5sum, sha256sum …

#include "../app/Dialogs/panerohash.h"

#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class PaneroHashTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QAtomicInt m_go{0};

    void write(const QString &name, const QByteArray &content)
    {
        QFile file(m_dir.filePath(name));
        QVERIFY(QDir().mkpath(QFileInfo(file).path()));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
    }
    /// The files of the tests: empty, small, larger than a block, a name with letters, a folder.
    QStringList files()
    {
        write(QStringLiteral("empty"), QByteArray());
        write(QStringLiteral("abc.txt"), "abc");
        write(QStringLiteral("large.bin"), QByteArray(3 * 1024 * 1024 + 17, 'x'));
        write(QString::fromUtf8("Größe 1.txt"), "more");
        write(QStringLiteral("sub/in.txt"), "in");
        return {QStringLiteral("empty"), QStringLiteral("abc.txt"), QStringLiteral("large.bin"), QString::fromUtf8("Größe 1.txt"), QStringLiteral("sub/in.txt")};
    }

private slots:
    void known_data()
    {
        QTest::addColumn<QString>("hash");
        QTest::newRow("md5") << "900150983cd24fb0d6963f7d28e17f72";
        QTest::newRow("sha1") << "a9993e364706816aba3e25717850c26c9cd0d89d";
        QTest::newRow("sha224") << "23097d223405d8228642a477bda255b32aadbce4bda0b3f7e36c9da7";
        QTest::newRow("sha256") << "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
        QTest::newRow("sha384") << "cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed8086072ba1e7cc2358baeca134c825a7";
        QTest::newRow("sha512") << "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f";
    }
    void known()
    {
        QFETCH(QString, hash);
        write(QStringLiteral("abc.txt"), "abc");
        const QString method = QString::fromLatin1(QTest::currentDataTag());
        QVERIFY(PaneroHash::knows(method));
        const auto result = PaneroHash::calculate(m_dir.path(), method, {QStringLiteral("abc.txt")}, m_go);
        QVERIFY(result.good);
        QCOMPARE(result.lines, QStringList{hash + QStringLiteral("  abc.txt")});
    }

    void asTheLinuxToolsWriteIt()
    {
        const QString tool = QStandardPaths::findExecutable(QStringLiteral("sha256sum"));
#ifdef Q_OS_WIN
        QSKIP("the tool of Linux");
#endif
        if (tool.isEmpty())
            QSKIP("no sha256sum");
        QStringList names = files();
        write(QStringLiteral("a\\b\nc.txt"), "odd");
        names << QStringLiteral("a\\b\nc.txt");
        QProcess process;
        process.setWorkingDirectory(m_dir.path());
        process.start(tool, QStringList{QStringLiteral("--")} + names);
        QVERIFY(process.waitForFinished());
        const QString expected = QString::fromUtf8(process.readAllStandardOutput());
        const auto result = PaneroHash::calculate(m_dir.path(), QStringLiteral("sha256"), names, m_go);
        QCOMPARE(result.lines.join(QLatin1Char('\n')) + QLatin1Char('\n'), expected);
        // and each reads what the other wrote
        write(QStringLiteral("both.sha256"), expected.toUtf8());
        const auto check = PaneroHash::check(m_dir.path(), QStringLiteral("sha256"), QStringLiteral("both.sha256"), m_go);
        QVERIFY2(check.good, qPrintable(check.lines.join(QLatin1Char('|')) + check.errors.join(QLatin1Char('|'))));
        QCOMPARE(check.lines.size(), names.size());
    }

    void differentAndMissing()
    {
        const auto made = PaneroHash::calculate(m_dir.path(), QStringLiteral("md5"), files(), m_go);
        QCOMPARE(made.lines.size(), 5);
        write(QStringLiteral("all.md5"), made.lines.join(QLatin1Char('\n')).toUtf8());
        QVERIFY(PaneroHash::check(m_dir.path(), QStringLiteral("md5"), QStringLiteral("all.md5"), m_go).good);
        write(QStringLiteral("abc.txt"), "abd");
        QVERIFY(QFile::remove(m_dir.filePath(QStringLiteral("empty"))));
        const auto check = PaneroHash::check(m_dir.path(), QStringLiteral("md5"), QStringLiteral("all.md5"), m_go);
        QVERIFY(!check.good);
        QCOMPARE(check.lines.at(0), QStringLiteral("empty: FAILED open or read"));
        QCOMPARE(check.lines.at(1), QStringLiteral("abc.txt: FAILED"));
        QCOMPARE(check.lines.at(2), QStringLiteral("large.bin: OK"));
        QCOMPARE(check.lines.at(3), QString::fromUtf8("Größe 1.txt: OK"));
        const auto gone = PaneroHash::calculate(m_dir.path(), QStringLiteral("md5"), {QStringLiteral("empty"), QStringLiteral("large.bin")}, m_go);
        QVERIFY(!gone.good);
        QCOMPARE(gone.lines.size(), 1);
        QCOMPARE(gone.errors.size(), 1);
    }

    void howOtherProgramsWriteIt()
    {
        files();
        write(QStringLiteral("abc.txt"), "abc");
        const QByteArray hash = "900150983CD24FB0D6963F7D28E17F72"; // large letters
        QString error;
        const QByteArray in = PaneroHash::ofFile(m_dir.filePath(QStringLiteral("sub/in.txt")), QStringLiteral("md5"), m_go, &error).toLatin1();
        // Windows' line ends, a byte order mark, a comment, "*", BSD's way, backslashes in a path
        write(QStringLiteral("odd.md5"), "\xef\xbb\xbf; made by a program\r\n" + hash + " *abc.txt\r\n\r\nMD5 (abc.txt) = " + hash + "\r\n" + in + "  sub"
#ifdef Q_OS_WIN
              "\\"
#else
              "/"
#endif
              "in.txt\r\n");
        const auto check = PaneroHash::check(m_dir.path(), QStringLiteral("md5"), QStringLiteral("odd.md5"), m_go);
        QVERIFY2(check.good, qPrintable(check.lines.join(QLatin1Char('|')) + check.errors.join(QLatin1Char('|'))));
        QCOMPARE(check.lines.size(), 3);
        write(QStringLiteral("none.md5"), "hello\nthere\n");
        const auto none = PaneroHash::check(m_dir.path(), QStringLiteral("md5"), QStringLiteral("none.md5"), m_go);
        QVERIFY(!none.good && none.lines.isEmpty() && none.errors.size() == 1);
        write(QStringLiteral("some.md5"), "hello\n" + hash + "  abc.txt\n");
        const auto some = PaneroHash::check(m_dir.path(), QStringLiteral("md5"), QStringLiteral("some.md5"), m_go);
        QVERIFY(!some.good && some.lines.size() == 1 && some.errors.size() == 1);
    }

    void stops()
    {
        const QStringList names = files();
        const QAtomicInt stop{1};
        const auto result = PaneroHash::calculate(m_dir.path(), QStringLiteral("md5"), names, stop);
        QVERIFY(result.lines.isEmpty() && !result.good);
    }
};

QTEST_GUILESS_MAIN(PaneroHashTest)
#include "panerohashtest.moc"

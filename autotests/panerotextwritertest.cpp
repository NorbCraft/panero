/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/TextTool/panerotextwriter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTest>

#include <csignal>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

/// Panero Text writes files itself: whole or not at all, and only what was typed.
class PaneroTextWriterTest : public QObject
{
    Q_OBJECT

private:
    static void write(const QString &path, const QByteArray &content)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
    }

    static QByteArray read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    static struct stat facts(const QString &path)
    {
        struct stat found = {};
        ::stat(QFile::encodeName(path).constData(), &found);
        return found;
    }

    /// While it lives no file can grow over @p bytes, as on a full disk.
    struct Full {
        explicit Full(rlim_t bytes)
        {
            ::signal(SIGXFSZ, SIG_IGN);
            ::getrlimit(RLIMIT_FSIZE, &before);
            rlimit now = before;
            now.rlim_cur = bytes;
            ::setrlimit(RLIMIT_FSIZE, &now);
        }
        ~Full()
        {
            ::setrlimit(RLIMIT_FSIZE, &before);
        }
        rlimit before = {};
    };

private Q_SLOTS:
    void replacesTheWholeFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("a.txt"));
        write(path, "old");
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup);
        const ino_t inode = facts(path).st_ino;
        const auto written = PaneroTextWriter::replace("new text", PaneroSafeWriter::snapshot(path));
        QCOMPARE(int(written.outcome), int(PaneroTextWriter::Written::Done));
        QCOMPARE(read(path), QByteArray("new text"));
        QCOMPARE(written.now.size, qint64(8));
        QVERIFY(facts(path).st_ino != inode);
        QCOMPARE(int(facts(path).st_mode & 0777), 0640);
        QCOMPARE(QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size(), 1);
    }

    void aFailureLeavesTheOldText_data()
    {
        QTest::addColumn<bool>("twoNames"); // then it is written in place
        QTest::newRow("replaced") << false;
        QTest::newRow("in place") << true;
    }

    void aFailureLeavesTheOldText()
    {
        QFETCH(bool, twoNames);
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("a.txt"));
        const QByteArray old(3000, 'o');
        write(path, old);
        if (twoNames)
            QVERIFY(QFile::link(path, dir.filePath(QStringLiteral("symbolic"))) && ::link(QFile::encodeName(path).constData(), QFile::encodeName(dir.filePath(QStringLiteral("b.txt"))).constData()) == 0);
        const auto original = PaneroSafeWriter::snapshot(path);
        {
            Full full(4096);
            const auto written = PaneroTextWriter::replace(QByteArray(100000, 'n'), original);
            QCOMPARE(int(written.outcome), int(PaneroTextWriter::Written::Failed));
            QVERIFY(!written.error.isEmpty());
        }
        QCOMPARE(read(path), old);
        QVERIFY(QDir(dir.path()).entryList({QStringLiteral(".panero*")}, QDir::Files | QDir::Hidden).isEmpty());
        // with room it is written, under both names
        QCOMPARE(int(PaneroTextWriter::replace(QByteArray(100000, 'n'), PaneroSafeWriter::snapshot(path)).outcome), int(PaneroTextWriter::Written::Done));
        QCOMPARE(read(path).size(), 100000);
        if (twoNames)
            QCOMPARE(read(dir.filePath(QStringLiteral("b.txt"))).size(), 100000);
    }

    void aFolderThatTakesNoNewFiles()
    {
        if (::geteuid() == 0)
            QSKIP("root may write everywhere");
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("a.txt"));
        write(path, "a longer old text");
        QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::ExeOwner);
        const auto written = PaneroTextWriter::replace("new", PaneroSafeWriter::snapshot(path));
        QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QCOMPARE(int(written.outcome), int(PaneroTextWriter::Written::Done));
        QCOMPARE(read(path), QByteArray("new"));
    }

    void neverOverAnotherVersion()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("a.txt"));
        write(path, "old");
        const auto original = PaneroSafeWriter::snapshot(path);
        write(path, "from another program");
        QCOMPARE(int(PaneroTextWriter::replace("mine", original).outcome), int(PaneroTextWriter::Written::Changed));
        QCOMPARE(read(path), QByteArray("from another program"));
    }

    void aNewFile()
    {
        const mode_t mask = ::umask(027);
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("new.txt"));
        QCOMPARE(int(PaneroTextWriter::create("text", path).outcome), int(PaneroTextWriter::Written::Done));
        ::umask(mask);
        QCOMPARE(read(path), QByteArray("text"));
        QCOMPARE(int(facts(path).st_mode & 0777), 0640); // as any other new file, not 600
        // never over a file that is there
        const auto again = PaneroTextWriter::create("other", path);
        QCOMPARE(int(again.outcome), int(PaneroTextWriter::Written::Failed));
        QCOMPARE(read(path), QByteArray("text"));
        QCOMPARE(QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size(), 1);
    }

    void theBytesOfAText()
    {
        PaneroTextWriter::Format format;
        bool ok = false;
        const QString text = QStringLiteral("Gr\u00fc\u00dfe\nzwei");
        format.encoding = "UTF-8";
        format.lineEnd = "\n";
        QCOMPARE(PaneroTextWriter::encode(text, format, &ok), QByteArray("Gr\xc3\xbc\xc3\x9f" "e\nzwei")); // nothing added at the end
        QVERIFY(ok);
        format.byteOrderMark = true;
        format.lineEnd = "\r\n";
        QCOMPARE(PaneroTextWriter::encode(text, format, &ok), QByteArray("\xef\xbb\xbfGr\xc3\xbc\xc3\x9f" "e\r\nzwei"));
        format.encoding = "UTF-16LE";
        QCOMPARE(PaneroTextWriter::encode(QStringLiteral("a\n"), format, &ok), QByteArray("\xff\xfe" "a\0\r\0\n\0", 8));
        format.byteOrderMark = false;
        format.lineEnd = "\n";
        format.encoding = "ISO-8859-1";
        QCOMPARE(PaneroTextWriter::encode(text, format, &ok), QByteArray("Gr\xfc\xdf" "e\nzwei"));
        QVERIFY(PaneroTextWriter::canEncode(text, "ISO-8859-1"));
        QVERIFY(!PaneroTextWriter::canEncode(QStringLiteral("5 \u20ac"), "ISO-8859-1"));
        QVERIFY(PaneroTextWriter::canEncode(QStringLiteral("5 \u20ac"), "UTF-8"));
    }

    void lineEnds()
    {
        const auto kinds = [](const QByteArray &bytes) {
            const auto ends = PaneroTextWriter::lineEnds(bytes);
            return (ends.lf ? QStringLiteral("lf ") : QString()) + (ends.crlf ? QStringLiteral("crlf ") : QString()) + (ends.cr ? QStringLiteral("cr ") : QString())
                + (ends.mixed() ? QStringLiteral("mixed") : QString());
        };
        QCOMPARE(kinds("one\ntwo\n"), QStringLiteral("lf "));
        QCOMPARE(kinds("one\r\ntwo\r\n"), QStringLiteral("crlf "));
        QCOMPARE(kinds("one\rtwo"), QStringLiteral("cr "));
        QCOMPARE(kinds("one\r\ntwo\n"), QStringLiteral("lf crlf mixed"));
        QCOMPARE(kinds(QByteArray("\xff\xfe" "a\0\r\0\n\0b\0\n\0", 12)), QStringLiteral("lf crlf mixed"));
        QVERIFY(PaneroTextWriter::isWide(QByteArray("\xff\xfe" "a\0", 4)));
        QVERIFY(!PaneroTextWriter::isWide("MZ"));
    }
};

QTEST_GUILESS_MAIN(PaneroTextWriterTest)

#include "panerotextwritertest.moc"

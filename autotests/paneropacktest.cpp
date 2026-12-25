/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Packing (Phase 25A, the owner's bug): a cancelled or failed packing leaves nothing
// behind (no partial archive, no packer's temporary file, no work folder), an
// existing archive stays untouched until the new one is complete, and a finished
// packing puts the archive at its name. Runs zip and tar on temporary folders with
// a temporary settings file; on Windows 7-Zip and Windows' own tar.

#include "Archive/krarchandler.h"
#include "Archive/paneroarchivepasswords.h"
#include "krglobal.h"
#include "../plugins/krarc/krlinecountingprocess.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFuture>
#include <QProcess>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QtConcurrent/QtConcurrentRun>

#include <KConfig>
#include <KConfigGroup>
#include <KZip>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

// the globals the Archive module uses (the application defines them in krglobal.cpp)
KConfig *KrGlobal::config = nullptr;
QWidget *KrGlobal::mainWindow = nullptr;
// nothing here asks for a password
PaneroArchivePasswords *PaneroArchivePasswords::self() { return nullptr; }
QString PaneroArchivePasswords::ask(const QString &, bool) { return QString(); }

namespace
{
#ifdef Q_OS_WIN
constexpr const char ZipProgram[] = "7z";
#else
constexpr const char ZipProgram[] = "zip";
#endif

QByteArray read(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void write(const QString &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    QVERIFY2(f.open(QIODevice::WriteOnly), qPrintable(path));
    f.write(content);
}

bool has(const char *program)
{
    return !KrArcBaseManager::findExecutable(QString::fromLatin1(program)).isEmpty();
}

/// whether the program for @p type is there
bool canPack(const QString &type)
{
#ifdef Q_OS_WIN
    Q_UNUSED(type)
    return has("7z");
#else
    return has(type.startsWith(QLatin1String("tar")) ? "tar" : type == QLatin1String("7z") ? "7z" : ZipProgram);
#endif
}

/// @p file becomes a gzip file (of the same name, with .gz)
bool gzip(const QString &file)
{
#ifdef Q_OS_WIN
    return QProcess::execute(QStringLiteral("7z"), {QStringLiteral("a"), QStringLiteral("-tgzip"), QStringLiteral("-bso0"), file + QStringLiteral(".gz"), file}) == 0
        && QFile::remove(file);
#else
    return QProcess::execute(QStringLiteral("gzip"), {file}) == 0;
#endif
}

/// what an archive holds, by the program itself; sorted
QStringList contentOf(const QString &archive, const QString &type)
{
    QProcess list;
    const bool by7z = type == QLatin1String("7z") || QLatin1String(ZipProgram) == QLatin1String("7z");
#ifdef Q_OS_WIN
    if (QFileInfo(archive).completeSuffix().startsWith(QLatin1String("tar."))) { // 7z shows only the tar in it
        QTemporaryDir dir;
        QProcess::execute(QStringLiteral("7z"), {QStringLiteral("x"), QStringLiteral("-bso0"), QStringLiteral("-o") + dir.path(), archive});
        return contentOf(dir.filePath(QDir(dir.path()).entryList(QDir::Files).value(0)), type);
    }
#endif
    if (by7z) {
        list.start(QStringLiteral("7z"), {QStringLiteral("l"), QStringLiteral("-ba"), QStringLiteral("-slt"), QStringLiteral("-sccUTF-8"), archive});
    } else if (type == QLatin1String("zip")) {
        list.start(QStringLiteral("unzip"), {QStringLiteral("-Z1"), archive});
    } else {
        list.start(QStringLiteral("tar"), {QStringLiteral("--quoting-style=literal"), QStringLiteral("-tf"), archive});
    }
    list.waitForFinished(10000);
    QStringList names;
    for (QString line : QString::fromUtf8(list.readAllStandardOutput()).remove(QLatin1Char('\r')).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (!by7z)
            names << line;
        else if (line.startsWith(QLatin1String("Path = ")))
            names << line.mid(7);
    }
    names.sort();
    return names;
}

/// cancels as soon as the packer reports its first file
class Observer : public KrArcObserver
{
public:
    bool cancelOnProgress = false;
    bool cancelled = false;
    bool cancelAtTheEnd = false; ///< in the moment the packer is done
    QString lastError;
    QString warned;
    int cancelAt = 0; ///< cancels when it is asked for the n-th time
    int asked = 0;
    QStringList steps;
    QStringList commandLines; ///< of the programs that ran (to look for a password)

    void processEvents() override
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
#ifdef Q_OS_LINUX
        const QString own = QString::number(QCoreApplication::applicationPid());
        const QDir tasks(QStringLiteral("/proc/%1/task").arg(own));
        for (const QString &task : tasks.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            for (const QByteArray &child : read(tasks.filePath(task + QStringLiteral("/children"))).simplified().split(' '))
                commandLines << QString::fromLocal8Bit(read(QStringLiteral("/proc/%1/cmdline").arg(QString::fromLatin1(child))).replace('\0', ' '));
        }
#endif
    }
    void subJobStarted(const QString &title, qulonglong) override { steps << title; }
    void subJobStopped() override { cancelled = cancelled || cancelAtTheEnd; }
    bool wasCancelled() override
    {
        ++asked;
        return cancelled || (cancelAt > 0 && asked >= cancelAt);
    }
    void error(const QString &e) override { lastError = e; }
    void detailedError(const QString &e, const QString &details) override { lastError = e + QLatin1Char(' ') + details; }
    void warning(const QString &what, const QString &details) override { warned = what + QLatin1Char(' ') + details; }
    void incrementProgress(int) override
    {
        if (cancelOnProgress)
            cancelled = true;
    }
};

QByteArray hashOf(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256);
}

/// what the destination folder holds apart from the archive (leftovers)
QStringList leftovers(const QString &dir, const QString &archive)
{
    QStringList names = QDir(dir).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
    names.removeAll(archive);
    return names;
}
} // namespace

class PaneroPackTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(m_home.isValid());
        qputenv("HOME", m_home.path().toLocal8Bit());
        KrGlobal::config = new KConfig(m_home.filePath(QStringLiteral("panerorc")), KConfig::SimpleConfig);
        if (!has(ZipProgram))
            QSKIP("zip is needed (7-Zip on Windows)");
        // sources: enough incompressible data for the packer to be cancelled while it runs
        QVERIFY(QDir().mkpath(m_src.filePath(QStringLiteral("data"))));
        for (int i = 0; i < 200; ++i) {
            QFile f(m_src.filePath(QStringLiteral("data/f%1.bin").arg(i, 3, 10, QLatin1Char('0'))));
            QVERIFY(f.open(QIODevice::WriteOnly));
            QByteArray block(256 * 1024, Qt::Uninitialized);
            QRandomGenerator::global()->fillRange(reinterpret_cast<quint32 *>(block.data()), block.size() / 4);
            f.write(block);
        }
        QFile small(m_src.filePath(QStringLiteral("new.txt")));
        QVERIFY(small.open(QIODevice::WriteOnly));
        small.write("new\n");
    }

    void cleanupTestCase()
    {
        delete KrGlobal::config;
        KrGlobal::config = nullptr;
    }

    void cancelledNewZipLeavesNothing()
    {
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("pack.zip"));
        Observer observer;
        observer.cancelOnProgress = true;
        KrArcHandler handler(nullptr);
        QVERIFY(!handler.pack({QStringLiteral("data")}, QStringLiteral("zip"), dest, 200, {}, &observer, m_src.path()));
        QVERIFY(observer.cancelled);
        QVERIFY2(!QFile::exists(dest), "the partial archive is removed");
        QCOMPARE(leftovers(out.path(), QStringLiteral("pack.zip")), QStringList());
    }

    void cancelledTarLeavesNothing()
    {
        if (!canPack(QStringLiteral("tar")))
            QSKIP("tar is needed");
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("pack.tar.gz"));
        Observer observer;
        observer.cancelOnProgress = true;
        KrArcHandler handler(nullptr);
        QVERIFY(!handler.pack({QStringLiteral("data")}, QStringLiteral("tar.gz"), dest, 200, {}, &observer, m_src.path()));
        QVERIFY(!QFile::exists(dest));
        QCOMPARE(leftovers(out.path(), QStringLiteral("pack.tar.gz")), QStringList());
    }

    void finishedZipIsInPlace()
    {
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("pack.zip"));
        Observer observer;
        KrArcHandler handler(nullptr);
        QVERIFY2(handler.pack({QStringLiteral("new.txt")}, QStringLiteral("zip"), dest, 1, {}, &observer, m_src.path()), qPrintable(observer.lastError));
        QVERIFY(QFile::exists(dest));
        QCOMPARE(leftovers(out.path(), QStringLiteral("pack.zip")), QStringList());
        KZip zip(dest);
        QVERIFY(zip.open(QIODevice::ReadOnly));
        QVERIFY(zip.directory()->entry(QStringLiteral("new.txt")));
    }

    void existingZipUntouchedWhenCancelled()
    {
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("pack.zip"));
        {
            Observer observer;
            KrArcHandler handler(nullptr);
            QVERIFY(handler.pack({QStringLiteral("new.txt")}, QStringLiteral("zip"), dest, 1, {}, &observer, m_src.path()));
        }
        const QByteArray before = hashOf(dest);
        Observer observer;
        observer.cancelOnProgress = true;
        KrArcHandler handler(nullptr);
        QVERIFY(!handler.pack({QStringLiteral("data")}, QStringLiteral("zip"), dest, 200, {{QStringLiteral("Existing"), QStringLiteral("add")}}, &observer, m_src.path()));
        QCOMPARE(hashOf(dest), before);
        QCOMPARE(leftovers(out.path(), QStringLiteral("pack.zip")), QStringList());
    }

    /// Cancel in the moment the packer is done: the archive took its place, "successfully".
    void cancelledAtTheEndIsCancelled()
    {
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("pack.zip"));
        Observer before, observer;
        KrArcHandler handler(nullptr);
        QVERIFY(handler.pack({QStringLiteral("new.txt")}, QStringLiteral("zip"), dest, 1, {}, &before, m_src.path()));
        const QByteArray old = hashOf(dest);
        observer.cancelAtTheEnd = true;
        QVERIFY(!handler.pack({QStringLiteral("data")}, QStringLiteral("zip"), dest, 200, {{QStringLiteral("Existing"), QStringLiteral("replace")}}, &observer, m_src.path()));
        QCOMPARE(hashOf(dest), old);
        QCOMPARE(leftovers(out.path(), QStringLiteral("pack.zip")), QStringList());
    }

    void aLargeArchiveIsCopiedUntilCancelled()
    {
        // review 1-19: "Add to It" copied the whole archive first; nothing could stop that,
        // and the window waited for it
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("pack.zip"));
        QFile large(dest); // (a sparse file; no packer sees it)
        QVERIFY(large.open(QIODevice::WriteOnly));
        QVERIFY(large.resize(60 << 20));
        large.close();
        Observer observer;
        observer.cancelAt = 3;
        KrArcHandler handler(nullptr);
        QVERIFY(!handler.pack({QStringLiteral("new.txt")}, QStringLiteral("zip"), dest, 1, {{QStringLiteral("Existing"), QStringLiteral("add")}}, &observer, m_src.path()));
        QVERIFY2(!observer.steps.contains(QStringLiteral("Packing File(s)")), qPrintable(observer.steps.join(QLatin1Char(','))));
        QCOMPARE(QFileInfo(dest).size(), qint64(60 << 20));
        QCOMPARE(leftovers(out.path(), QStringLiteral("pack.zip")), QStringList());
    }

    void packerOptions()
    {
        // review 1-22: two options were given to the packer as one
        QTemporaryDir out;
        KrArcHandler handler(nullptr);
        Observer observer;
        const QString dest = out.filePath(QStringLiteral("pack.zip"));
#ifdef Q_OS_WIN
        const QString TwoSwitches = QStringLiteral("-mx0 -ssw");
#else
        const QString TwoSwitches = QStringLiteral("-0 -X");
#endif
        QVERIFY2(handler.pack({QStringLiteral("new.txt")}, QStringLiteral("zip"), dest, 1, {{QStringLiteral("CommandLineSwitches"), TwoSwitches}}, &observer, m_src.path()),
                 qPrintable(observer.lastError));
        QCOMPARE(contentOf(dest, QStringLiteral("zip")), QStringList{QStringLiteral("new.txt")});
        QVERIFY(!handler.pack({QStringLiteral("new.txt")}, QStringLiteral("zip"), out.filePath(QStringLiteral("b.zip")), 1,
                              {{QStringLiteral("CommandLineSwitches"), QStringLiteral("-0 \"-X")}}, &observer, m_src.path()));
        QVERIFY(observer.lastError.contains(QLatin1String("quotation marks")));
    }

    void debianPackagesAreTested()
    {
        // review 1-22: Test Archive said "test failed" for every package
        if (!has("dpkg-deb"))
            QSKIP("dpkg is needed");
        QTemporaryDir dir;
        write(dir.filePath(QStringLiteral("p/DEBIAN/control")), "Package: a\nVersion: 1\nArchitecture: all\nMaintainer: A <a@example.org>\nDescription: a\n");
        write(dir.filePath(QStringLiteral("p/usr/share/a.txt")), QByteArray(200000, 'a'));
        const QString package = dir.filePath(QStringLiteral("a.deb"));
        QCOMPARE(QProcess::execute(QStringLiteral("dpkg-deb"), {QStringLiteral("-b"), dir.filePath(QStringLiteral("p")), package}), 0);
        KrArcHandler handler(nullptr);
        Observer observer;
        QVERIFY(handler.test(package, QStringLiteral("deb"), QString(), &observer, 0));
        QFile file(package);
        QVERIFY(file.resize(file.size() - 100)); // cut off
        QVERIFY(!handler.test(package, QStringLiteral("deb"), QString(), &observer, 0));
    }

    void programsAnswerInEnglish()
    {
        // review 1-21: Panero reads what a packer or sha256sum says
        qputenv("LC_ALL", "de_DE.UTF-8");
        KrLinecountingProcess process;
        qunsetenv("LC_ALL");
        const QProcessEnvironment env = process.processEnvironment();
        QVERIFY(!env.contains(QStringLiteral("LC_ALL")));
        QCOMPARE(env.value(QStringLiteral("LC_MESSAGES")), QStringLiteral("C"));
        QCOMPARE(env.value(QStringLiteral("LC_CTYPE")), QStringLiteral("de_DE.UTF-8")); // names keep their "ü"
    }

    void existingZipIsUpdated()
    {
        // zip adds to an existing archive (the overwrite question says so); that stays
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("pack.zip"));
        KrArcHandler handler(nullptr);
        Observer first;
        QVERIFY(handler.pack({QStringLiteral("new.txt")}, QStringLiteral("zip"), dest, 1, {}, &first, m_src.path()));
        Observer second;
        QVERIFY2(handler.pack({QStringLiteral("data/f000.bin")}, QStringLiteral("zip"), dest, 1, {{QStringLiteral("Existing"), QStringLiteral("add")}}, &second, m_src.path()), qPrintable(second.lastError));
        KZip zip(dest);
        QVERIFY(zip.open(QIODevice::ReadOnly));
        QVERIFY(zip.directory()->entry(QStringLiteral("new.txt")));
        QVERIFY(zip.directory()->entry(QStringLiteral("data")));
        QCOMPARE(leftovers(out.path(), QStringLiteral("pack.zip")), QStringList());
    }

    void aNameIsNeverAnOption_data()
    {
        QTest::addColumn<QString>("type");
        for (const char *type : {"tar", "tar.gz", "tar.xz", "tar.bz2", "zip", "7z"})
            QTest::newRow(type) << QString::fromLatin1(type);
    }

    void aNameIsNeverAnOption()
    {
        // review 1-1: with these names in the folder tar and zip ran x.sh
        QFETCH(QString, type);
        if (!canPack(type))
            QSKIP("its program is needed");
        QTemporaryDir source, out;
        QStringList names = {QStringLiteral("--checkpoint=1"), QStringLiteral("--checkpoint-action=exec=sh x.sh"), QStringLiteral("-T"),
                             QStringLiteral("-TT sh x.sh #"), QStringLiteral("-notes.txt"), QStringLiteral("@list"), QStringLiteral("a*b.txt"),
                             QStringLiteral("n.txt")};
#ifdef Q_OS_WIN
        names.removeAll(QStringLiteral("a*b.txt")); // no name there
#endif
        for (const QString &name : names)
            write(source.filePath(name), "content of " + name.toUtf8());
        write(source.filePath(QStringLiteral("x.sh")), "touch \"$(dirname \"$0\")/EXECUTED\"; touch '" + QFile::encodeName(source.filePath(QStringLiteral("EXECUTED"))) + "'");
        write(source.filePath(QStringLiteral("axxb.txt")), "not marked");
        const QString dest = out.filePath(QStringLiteral("pack.") + type);
        Observer observer;
        KrArcHandler handler(nullptr);
        QVERIFY2(handler.pack(names, type, dest, 8, {}, &observer, source.path()), qPrintable(observer.lastError));
        QVERIFY2(!QFile::exists(source.filePath(QStringLiteral("EXECUTED"))), "a file name ran a program");
        QStringList expected = names;
        expected.sort();
        QCOMPARE(contentOf(dest, type.startsWith(QLatin1String("tar")) ? QStringLiteral("tar") : type), expected);
    }

    void replaceStartsANewArchive_data()
    {
        aNameIsNeverAnOption_data();
    }

    void replaceStartsANewArchive()
    {
        // review 1-3: Replace kept the old files in a 7z
        QFETCH(QString, type);
        if (!canPack(type))
            QSKIP("its program is needed");
        QTemporaryDir source, out;
        write(source.filePath(QStringLiteral("old-secret.txt")), "old");
        write(source.filePath(QStringLiteral("new.txt")), "new");
        const QString dest = out.filePath(QStringLiteral("box.") + type);
        const QString kind = type.startsWith(QLatin1String("tar")) ? QStringLiteral("tar") : type;
        KrArcHandler handler(nullptr);
        Observer observer;
        QVERIFY(handler.pack({QStringLiteral("old-secret.txt")}, type, dest, 1, {}, &observer, source.path()));
        // nobody was asked: the archive there stays, the new one gets a free name
        QVERIFY(handler.pack({QStringLiteral("new.txt")}, type, dest, 1, {}, &observer, source.path()));
        QCOMPARE(contentOf(dest, kind), QStringList{QStringLiteral("old-secret.txt")});
        QCOMPARE(contentOf(out.filePath(QStringLiteral("box (2).") + type), kind), QStringList{QStringLiteral("new.txt")});
        QVERIFY(handler.pack({QStringLiteral("new.txt")}, type, dest, 1, {{QStringLiteral("Existing"), QStringLiteral("replace")}}, &observer, source.path()));
        QCOMPARE(contentOf(dest, kind), QStringList{QStringLiteral("new.txt")});
        QCOMPARE(leftovers(out.path(), QFileInfo(dest).fileName()), QStringList{QStringLiteral("box (2).") + type});
    }

    void endings()
    {
        QCOMPARE(KrArcHandler::nameEnding(QStringLiteral("Photos 2025.tar.gz")), QStringLiteral("tar.gz"));
        QCOMPARE(KrArcHandler::nameEnding(QStringLiteral("a.TAR.XZ")), QStringLiteral("TAR.XZ"));
        QCOMPARE(KrArcHandler::nameEnding(QStringLiteral("notes.txt.gz")), QStringLiteral("gz"));
        QCOMPARE(KrArcHandler::nameEnding(QStringLiteral("v1.2.zip")), QStringLiteral("zip"));
        QCOMPARE(KrArcHandler::nameEnding(QStringLiteral("a.tar")), QStringLiteral("tar"));
        QCOMPARE(KrArcHandler::nameEnding(QStringLiteral("README")), QString());
    }

    void aTarIsKnownByItsHeader_data()
    {
        QTest::addColumn<QByteArray>("checksum"); // "%1" is the number
        QTest::newRow("six digits") << QByteArray("0%1", 3) + QByteArray("\0 ", 2);
        QTest::newRow("five digits") << QByteArray("%1\0  ", 5);
        QTest::newRow("spaces") << QByteArray("  %1\0 ", 6).left(6);
    }

    void aTarIsKnownByItsHeader()
    {
        // a header with few letters has a small checksum: "005…"; it was compared with "05…"
        QFETCH(QByteArray, checksum);
        QByteArray block(512, '\0');
        block.replace(0, 5, "a.txt");
        block.replace(100, 7, "0000644");
        block.replace(124, 11, "00000000000");
        block[156] = '0';
        unsigned sum = 8 * ' ';
        for (const char c : qAsConst(block))
            sum += static_cast<unsigned char>(c);
        QByteArray field = QByteArray(checksum).replace("%1", QByteArray::number(sum, 8).rightJustified(5, checksum.startsWith(' ') ? ' ' : '0')).left(8);
        block.replace(148, field.size(), field);
        QTemporaryDir dir;
        KrArcHandler handler(nullptr);
        bool encrypted = false;
        write(dir.filePath(QStringLiteral("a")), block + QByteArray(1536, '\0'));
        QCOMPARE(handler.getType(encrypted, dir.filePath(QStringLiteral("a")), QString()), QStringLiteral("tar"));
        if (!has("7z"))
            QSKIP("7z is needed for the rest");
        for (const char *kind : {"gzip", "bzip2", "xz"}) {
            const QString packed = dir.filePath(QString::fromLatin1(kind));
            QCOMPARE(QProcess::execute(QStringLiteral("7z"), {QStringLiteral("a"), QStringLiteral("-bso0"), QStringLiteral("-t") + QString::fromLatin1(kind), packed + QStringLiteral(".x"), dir.filePath(QStringLiteral("a"))}), 0);
            QCOMPARE(handler.getType(encrypted, packed + QStringLiteral(".x"), QString()), QString(QString::fromLatin1(kind) == QLatin1String("gzip") ? "tgz" : QString::fromLatin1(kind) == QLatin1String("xz") ? "txz" : "tbz"));
        }
        block[0] = 'b'; // the checksum is wrong: no tar
        write(dir.filePath(QStringLiteral("a")), block + QByteArray(1536, '\0'));
        QCOMPARE(handler.getType(encrypted, dir.filePath(QStringLiteral("a")), QString()), QString());
    }

    void thereAndBack_data()
    {
        aNameIsNeverAnOption_data();
    }

    void thereAndBack()
    {
        // names in every language, folders, and every byte
        QFETCH(QString, type);
        if (!canPack(type))
            QSKIP("its program is needed");
        QTemporaryDir source, out;
        QByteArray every;
        for (int i = 0; i < 70000; ++i)
            every += char(i % 256);
        const QStringList files = {QString::fromUtf8("Größe & mehr.txt"), QString::fromUtf8("日本.bin"), QString::fromUtf8("Ordner Ü/日本 100%.bin"),
                                   QStringLiteral("empty.txt")};
        for (const QString &file : files)
            write(source.filePath(file), file.startsWith(QLatin1String("empty")) ? QByteArray() : every + file.toUtf8());
        const QString dest = out.filePath(QStringLiteral("box.") + type);
        Observer observer;
        KrArcHandler handler(nullptr);
        QVERIFY2(handler.pack({files.at(0), files.at(1), QString::fromUtf8("Ordner Ü"), files.at(3)}, type, dest, 5, {}, &observer, source.path()), qPrintable(observer.lastError));
        QCOMPARE(observer.warned, QString());
        QCOMPARE(leftovers(out.path(), QFileInfo(dest).fileName()), QStringList());
        bool encrypted = false;
        const QString found = handler.getType(encrypted, dest, QString());
        QVERIFY2(handler.test(dest, found, QString(), &observer), qPrintable(found));
        QDir(out.path()).mkpath(QStringLiteral("back"));
        QVERIFY2(handler.unpack(dest, found, QString(), out.filePath(QStringLiteral("back")), &observer), qPrintable(observer.lastError));
        for (const QString &file : files) {
            QVERIFY2(QFile::exists(out.filePath(QStringLiteral("back/") + file)), qPrintable(file));
            QCOMPARE(read(out.filePath(QStringLiteral("back/") + file)), read(source.filePath(file)));
        }
        QCOMPARE(QDir(out.filePath(QStringLiteral("back"))).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size(), 4);
    }

    void aDamagedTarIsSaid()
    {
        if (!canPack(QStringLiteral("tar.gz")))
            QSKIP("its program is needed");
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("box.tar.gz"));
        Observer observer;
        KrArcHandler handler(nullptr);
        QVERIFY(handler.pack({QStringLiteral("data/f000.bin")}, QStringLiteral("tar.gz"), dest, 1, {}, &observer, m_src.path()));
        QFile file(dest);
        QVERIFY(file.resize(file.size() / 2)); // cut off
        KConfigGroup(KrGlobal::config, "Archives").writeEntry("Test Before Unpack", false);
        QDir(out.path()).mkpath(QStringLiteral("back"));
        QVERIFY(!handler.unpack(dest, QStringLiteral("tgz"), QString(), out.filePath(QStringLiteral("back")), &observer));
        QVERIFY(!observer.lastError.isEmpty());
        QCOMPARE(QDir(out.filePath(QStringLiteral("back"))).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList());
        KConfigGroup(KrGlobal::config, "Archives").deleteEntry("Test Before Unpack");
    }

    void anUnreadableFileIsSaid_data()
    {
        aNameIsNeverAnOption_data();
    }

    void anUnreadableFileIsSaid()
    {
        // review 1-4: a 7z without that file was reported as done
        QFETCH(QString, type);
        if (!canPack(type))
            QSKIP("its program is needed");
        QTemporaryDir source, out;
        write(source.filePath(QStringLiteral("d/ok.txt")), "ok");
        write(source.filePath(QStringLiteral("d/no.txt")), "no");
#ifdef Q_OS_WIN // another program holds it
        const HANDLE held = CreateFileW(reinterpret_cast<const wchar_t *>(source.filePath(QStringLiteral("d/no.txt")).utf16()), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(held != INVALID_HANDLE_VALUE);
#else
        QFile::setPermissions(source.filePath(QStringLiteral("d/no.txt")), QFile::Permissions());
#endif
        if (QFile(source.filePath(QStringLiteral("d/no.txt"))).open(QIODevice::ReadOnly))
            QSKIP("root may read everything");
        const QString dest = out.filePath(QStringLiteral("half.") + type);
        Observer observer;
        KrArcHandler handler(nullptr);
        const bool packed = handler.pack({QStringLiteral("d")}, type, dest, 2, {}, &observer, source.path());
#ifdef Q_OS_WIN
        CloseHandle(held);
#endif
        // tar gives up (an error), the others go on (a warning): never without a word
        QVERIFY2(packed ? observer.warned.contains(QLatin1String("no.txt")) : observer.lastError.contains(QLatin1String("no.txt")),
                 qPrintable(observer.warned + observer.lastError));
        QCOMPARE(QFile::exists(dest), packed);
    }

    void aPasswordIsNotOnTheCommandLine_data()
    {
        QTest::addColumn<QString>("type");
        QTest::newRow("7z") << QStringLiteral("7z");
        QTest::newRow("zip") << QStringLiteral("zip");
    }

    void aPasswordIsNotOnTheCommandLine()
    {
        // review 1-16
        QFETCH(QString, type);
        if (!has("7z"))
            QSKIP("7z is needed");
        const QString secret = type == QLatin1String("7z") ? QStringLiteral("Gr\u00fcner Tee 42") : QStringLiteral("Green \"Tea\" 42");
        QTemporaryDir out;
        const QString dest = out.filePath(QStringLiteral("safe.") + type);
        Observer observer;
        KrArcHandler handler(nullptr);
        QVERIFY2(handler.pack({QStringLiteral("data/f000.bin"), QStringLiteral("data/f001.bin")}, type, dest, 2, {{QStringLiteral("Password"), secret}}, &observer, m_src.path()),
                 qPrintable(observer.lastError));
        // it is needed, and the right one opens it
        Observer wrong;
        QVERIFY(!handler.test(dest, type, QStringLiteral("wrong"), &wrong));
        QVERIFY2(handler.test(dest, type, secret, &observer), qPrintable(observer.lastError));
        QDir(out.path()).mkpath(QStringLiteral("to"));
        QVERIFY2(handler.unpack(dest, type, secret, out.filePath(QStringLiteral("to")), &observer), qPrintable(observer.lastError));
        QCOMPARE(hashOf(out.filePath(QStringLiteral("to/data/f000.bin"))), hashOf(m_src.filePath(QStringLiteral("data/f000.bin"))));
#ifdef Q_OS_LINUX
        QVERIFY(!observer.commandLines.filter(QStringLiteral("safe.")).isEmpty());
#endif
        QCOMPARE(observer.commandLines.filter(secret), QStringList());
    }

    void aCompressedFileInItsOwnFolder()
    {
        // review 1-2: a gzip file without an ending was emptied by unpacking it there
        QTemporaryDir dir;
        const QByteArray text = QByteArray("a long text\n").repeated(5000);
        write(dir.filePath(QStringLiteral("backup")), text);
        QVERIFY(gzip(dir.filePath(QStringLiteral("backup"))));
        QVERIFY(QFile::rename(dir.filePath(QStringLiteral("backup.gz")), dir.filePath(QStringLiteral("backup"))));
        const QByteArray before = hashOf(dir.filePath(QStringLiteral("backup")));
        Observer observer;
        KrArcHandler handler(nullptr);
        QVERIFY2(handler.unpack(dir.filePath(QStringLiteral("backup")), QStringLiteral("gzip"), QString(), dir.path(), &observer), qPrintable(observer.lastError));
        QCOMPARE(hashOf(dir.filePath(QStringLiteral("backup"))), before);
        QCOMPARE(read(dir.filePath(QStringLiteral("backup (extracted)"))), text);
    }

    void aDamagedArchiveLeavesWhatIsThere()
    {
        QTemporaryDir dir;
        write(dir.filePath(QStringLiteral("x")), "precious");
        QByteArray packed;
        {
            QTemporaryDir source;
            write(source.filePath(QStringLiteral("x")), QByteArray("new content ").repeated(9000) + hashOf(m_src.filePath(QStringLiteral("data/f000.bin"))));
            QVERIFY(gzip(source.filePath(QStringLiteral("x"))));
            packed = read(source.filePath(QStringLiteral("x.gz")));
        }
        KConfigGroup(KrGlobal::config, "Archives").writeEntry("Test Before Unpack", false);
        write(dir.filePath(QStringLiteral("x.gz")), packed.left(packed.size() - 20));
        Observer observer;
        KrArcHandler handler(nullptr);
        QVERIFY(!handler.unpack(dir.filePath(QStringLiteral("x.gz")), QStringLiteral("gzip"), QString(), dir.path(), &observer));
        QCOMPARE(read(dir.filePath(QStringLiteral("x"))), QByteArray("precious"));
        // a good one asks first: this observer has no answer, so nothing is replaced
        write(dir.filePath(QStringLiteral("x.gz")), packed);
        QVERIFY(!handler.unpack(dir.filePath(QStringLiteral("x.gz")), QStringLiteral("gzip"), QString(), dir.path(), &observer));
        QCOMPARE(read(dir.filePath(QStringLiteral("x"))), QByteArray("precious"));
        QCOMPARE(QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name), QStringList({QStringLiteral("x"), QStringLiteral("x.gz")}));
        KConfigGroup(KrGlobal::config, "Archives").deleteEntry("Test Before Unpack");
    }

    void twoPackagesAtTheSameTime()
    {
        // review 1-10: both went through /tmp/contents.tar
        if (!has("dpkg-deb"))
            QSKIP("dpkg-deb is needed");
        QTemporaryDir dir;
        const QStringList names = {QStringLiteral("one"), QStringLiteral("two")};
        for (const QString &name : names) {
            const QString root = dir.filePath(name + QStringLiteral("-src"));
            write(root + QStringLiteral("/DEBIAN/control"), "Package: " + name.toUtf8() + "\nVersion: 1\nArchitecture: all\nMaintainer: Test <test@example.invalid>\nDescription: test\n");
            for (int i = 0; i < 40; ++i)
                write(root + QStringLiteral("/usr/share/%1/%1-%2.bin").arg(name).arg(i), read(m_src.filePath(QStringLiteral("data/f%1.bin").arg(i, 3, 10, QLatin1Char('0')))));
            QProcess build;
            build.start(QStringLiteral("dpkg-deb"), {QStringLiteral("-Znone"), QStringLiteral("--root-owner-group"), QStringLiteral("-b"), root, dir.filePath(name + QStringLiteral(".deb"))});
            QVERIFY(build.waitForFinished(30000) && build.exitCode() == 0);
            QDir().mkpath(dir.filePath(name));
        }
        KConfigGroup(KrGlobal::config, "Archives").writeEntry("Supported Packers", KrArcHandler::supportedPackers());
        QVector<QFuture<QString>> jobs;
        for (const QString &name : names) {
            jobs << QtConcurrent::run([&dir, name]() {
                Observer observer;
                KrArcHandler handler(nullptr);
                const bool ok = handler.unpack(dir.filePath(name + QStringLiteral(".deb")), QStringLiteral("deb"), QString(), dir.filePath(name), &observer);
                return ok ? QString() : QStringLiteral("failed: ") + observer.lastError;
            });
        }
        for (auto &job : jobs)
            QCOMPARE(job.result(), QString());
        for (const QString &name : names)
            QCOMPARE(QDir(dir.filePath(name + QStringLiteral("/usr/share"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot), QStringList{name});
        for (int i = 0; i < 40; ++i)
            QCOMPARE(hashOf(dir.filePath(QStringLiteral("two/usr/share/two/two-%1.bin").arg(i))), hashOf(m_src.filePath(QStringLiteral("data/f%1.bin").arg(i, 3, 10, QLatin1Char('0')))));
    }

private:
    QTemporaryDir m_home;
    QTemporaryDir m_src;
};

QTEST_GUILESS_MAIN(PaneroPackTest)
#include "paneropacktest.moc"

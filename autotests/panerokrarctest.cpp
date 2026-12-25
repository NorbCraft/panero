/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Archives opened as folders (the krarc worker): every name is a name (review 1-10), a
// password is never on a command line (1-16), two packages opened in the same second keep
// apart (1-11), and a file comes out byte for byte. Runs the built worker in kioslave5 with a
// home and a session bus of its own, on Windows with Panero's pipe (D-078).

#include "../plugins/krarc/paneroarchivebus.h"

#include <QDBusConnection>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <KIO/CopyJob>
#include <KIO/DeleteJob>
#include <KIO/ListJob>
#include <KIO/MkdirJob>
#include <KIO/SimpleJob>
#include <KIO/StoredTransferJob>

#ifdef Q_OS_WIN
#include "../app/windows/paneropipe.h"
#endif

/// Answers the worker instead of Panero's pop-up (PaneroArchivePasswords).
class Passwords : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", PANERO_APP_ID ".Archives")
public:
    QStringList answers; ///< one for every question; an empty one is Cancel
    QStringList questions; ///< "archive", or "archive after a wrong one"
    int notAsked = 0;
    QStringList forgotten;
public Q_SLOTS:
    int password(const QString &archive, const QString &tried, bool mayAsk, QString &password)
    {
        if (!mayAsk) {
            ++notAsked;
            return PaneroArchiveBus::NotAsked;
        }
        questions << QFileInfo(archive).fileName() + (tried.isEmpty() ? QString() : QStringLiteral(" after ") + tried);
        password = answers.isEmpty() ? QString() : answers.takeFirst();
        return password.isEmpty() ? PaneroArchiveBus::Cancelled : PaneroArchiveBus::Given;
    }
    void forget(const QString &, const QString &tried) { forgotten << tried; }
};

class PaneroKrArcTest : public QObject
{
    Q_OBJECT
private:
    QTemporaryDir m_home;
#ifndef Q_OS_WIN
    QProcess m_bus;
#endif
    const QString Right = QStringLiteral("pass-word-17");
    Passwords m_passwords;

    static void write(const QString &path, const QByteArray &data)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(data);
    }
    static int run(const QString &dir, const QString &program, const QStringList &arguments)
    {
        QProcess process;
        process.setWorkingDirectory(dir);
        process.setStandardOutputFile(QProcess::nullDevice());
        process.start(program, arguments);
        process.closeWriteChannel();
        process.waitForFinished(20000);
        return process.exitCode();
    }
    static QUrl inArchive(const QString &archive, const QString &name)
    {
        QUrl url;
        url.setScheme(QStringLiteral("krarc"));
        url.setPath(archive + QLatin1Char('/') + name);
        return url;
    }
    static QByteArray get(const QUrl &url, QString *error = nullptr, bool mayAsk = true, int *code = nullptr)
    {
        KIO::StoredTransferJob *job = KIO::storedGet(url, KIO::Reload, KIO::HideProgressInfo);
        if (!mayAsk)
            job->addMetaData(QLatin1String(PaneroArchiveBus::MayAsk), QStringLiteral("0"));
        const bool ok = job->exec();
        if (code)
            *code = job->error();
        if (error)
            *error = ok ? QString() : QStringLiteral("%1 %2").arg(job->error()).arg(job->errorString());
        return job->data();
    }
    static QStringList names(const QString &archive, int *code = nullptr)
    {
        QStringList result;
        KIO::ListJob *job = KIO::listDir(inArchive(archive, QString()), KIO::HideProgressInfo);
        connect(job, &KIO::ListJob::entries, [&result](KIO::Job *, const KIO::UDSEntryList &list) {
            for (const KIO::UDSEntry &entry : list)
                result << entry.stringValue(KIO::UDSEntry::UDS_NAME);
        });
        job->exec();
        if (code)
            *code = job->error();
        result.removeAll(QStringLiteral("."));
        result.sort();
        return result;
    }
#ifndef Q_OS_WIN
    /// 7z, zip and unzip that write their command line down and then do their work
    void spyOn(const QString &program)
    {
        const QString path = m_home.filePath(QStringLiteral("bin/") + program);
        write(path, "#!/bin/sh\nprintf '%s ' \"" + program.toUtf8() + "\" \"$@\" >> '" + m_home.filePath(QStringLiteral("commands")).toUtf8()
                        + "'\nexec " + QStandardPaths::findExecutable(program).toUtf8() + " \"$@\"\n");
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    QByteArray commands()
    {
        QFile file(m_home.filePath(QStringLiteral("commands")));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
#endif

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        write(m_home.filePath(QStringLiteral("archives.conf")), "[kio_krarc]\nEnableWrite=true\n");
        qputenv("PANERO_ARCHIVE_CONFIG", QFile::encodeName(m_home.filePath(QStringLiteral("archives.conf"))));
        // (the variable: another build's worker, to see the test fail)
        const QString plugins = qEnvironmentVariable("PANERO_TEST_PLUGINS", QStringLiteral(KRARC_PLUGINS));
        qputenv("QT_PLUGIN_PATH", QFile::encodeName(plugins + QDir::listSeparator() + qEnvironmentVariable("QT_PLUGIN_PATH")));
        QCoreApplication::addLibraryPath(plugins);
#ifdef Q_OS_WIN
        if (QStandardPaths::findExecutable(QStringLiteral("7z")).isEmpty())
            QSKIP("7z is not there");
        for (const char *name : {"TMP", "TEMP"})
            qputenv(name, QFile::encodeName(QDir::toNativeSeparators(m_home.path())));
        const QString name = QStringLiteral("archives-%1").arg(QCoreApplication::applicationPid());
        static PaneroPipe pipe(name, [this](const QString &method, const QVariantList &arguments, const PaneroPipe::Reply &reply) {
            QMetaObject::invokeMethod(&m_passwords, [=]() {
                if (method == QLatin1String("forget")) {
                    m_passwords.forget(arguments.at(0).toString(), arguments.at(1).toString());
                    return reply(QVariant());
                }
                QString given;
                const int answer = m_passwords.password(arguments.at(0).toString(), arguments.at(1).toString(), arguments.at(2).toBool(), given);
                reply(QVariantList{answer, given});
            }, Qt::QueuedConnection);
        });
        QVERIFY(pipe.claim());
        qputenv(PaneroArchiveBus::NameVariable, name.toLatin1());
#else
        for (const char *program : {"7z", "zip", "unzip", "dbus-daemon"}) {
            if (QStandardPaths::findExecutable(QLatin1String(program)).isEmpty())
                QSKIP("7z, zip, unzip or dbus-daemon is not there");
        }
        for (const char *name : {"HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_DATA_HOME", "TMPDIR"}) {
            const QString dir = m_home.filePath(QString::fromLatin1(name).toLower());
            QDir().mkpath(dir);
            qputenv(name, QFile::encodeName(dir));
        }
        m_bus.start(QStringLiteral("dbus-daemon"), {QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address")});
        QVERIFY(m_bus.waitForReadyRead(5000));
        qputenv("DBUS_SESSION_BUS_ADDRESS", m_bus.readLine().trimmed());

        spyOn(QStringLiteral("7z"));
        spyOn(QStringLiteral("zip"));
        spyOn(QStringLiteral("unzip"));
        qputenv("PATH", QFile::encodeName(m_home.filePath(QStringLiteral("bin"))) + ':' + qgetenv("PATH"));

        QVERIFY(QDBusConnection::sessionBus().registerObject(QLatin1String(PaneroArchiveBus::ObjectPath), &m_passwords, QDBusConnection::ExportAllSlots));
        qputenv(PaneroArchiveBus::NameVariable, QDBusConnection::sessionBus().baseService().toLatin1());
#endif
    }
    void cleanupTestCase()
    {
#ifndef Q_OS_WIN
        m_bus.kill();
        m_bus.waitForFinished();
#endif
    }

    void folders_data()
    {
        oddNames_data();
    }
    void folders()
    {
        QFETCH(QString, type);
        const QString dir = m_home.filePath(QStringLiteral("folders-") + type);
        QByteArray every; // line ends of both systems, a Ctrl+Z, zeros
        for (int i = 0; i < 100000; ++i)
            every += char(i % 256);
        every += "\r\n\n\r\x1a the end";
        const QString umlauts = QString::fromUtf8("Größe & mehr.bin");
        const QString kanji = QString::fromUtf8("日本.bin");
        write(dir + QStringLiteral("/in/one.txt"), "one");
        write(dir + QStringLiteral("/in/sub/") + umlauts, every);
        write(dir + QStringLiteral("/in/sub/deeper/") + kanji, every);
        const QString archive = dir + QStringLiteral("/folders.") + type;
        QCOMPARE(run(dir + QStringLiteral("/in"), QStringLiteral("7z"), {QStringLiteral("a"), QStringLiteral("-t") + type, archive, QStringLiteral(".")}), 0);

        QCOMPARE(names(archive), QStringList({QStringLiteral("one.txt"), QStringLiteral("sub")}));
        const QString sub = archive + QStringLiteral("/sub");
        QCOMPARE(names(sub), QStringList({umlauts, QStringLiteral("deeper")}));
        QCOMPARE(names(sub + QStringLiteral("/deeper")), QStringList{kanji});
        QString error;
        QVERIFY(get(inArchive(sub, umlauts), &error) == every);
        QCOMPARE(error, QString());
        QVERIFY(get(inArchive(sub, QStringLiteral("deeper/") + kanji), &error) == every);
        QCOMPARE(error, QString());

        QTest::qSleep(1100); // the worker looks at the archive's time
        const QString added = QString::fromUtf8("hinzugefügt.bin");
        KIO::StoredTransferJob *put = KIO::storedPut(every, inArchive(sub, added), -1, KIO::HideProgressInfo);
        QVERIFY2(put->exec(), qPrintable(put->errorString()));
        KIO::MkdirJob *folder = KIO::mkdir(inArchive(sub, QStringLiteral("new folder")));
        QVERIFY2(folder->exec(), qPrintable(folder->errorString()));
        KIO::SimpleJob *rename = KIO::rename(inArchive(sub, umlauts), inArchive(sub, QStringLiteral("renamed.bin")), KIO::HideProgressInfo);
        QVERIFY2(rename->exec(), qPrintable(rename->errorString()));
        KIO::SimpleJob *del = KIO::file_delete(inArchive(sub, QStringLiteral("deeper/") + kanji), KIO::HideProgressInfo);
        QVERIFY2(del->exec(), qPrintable(del->errorString()));
        QStringList expected{added, QStringLiteral("new folder"), QStringLiteral("renamed.bin")};
        QStringList now = names(sub);
        now.removeAll(QStringLiteral("deeper")); // (some archives keep the empty folder)
        QCOMPARE(now, expected);
        QVERIFY(get(inArchive(sub, added), &error) == every);
        QCOMPARE(error, QString());
        QVERIFY(get(inArchive(sub, QStringLiteral("renamed.bin")), &error) == every);
        QCOMPARE(error, QString());
        QCOMPARE(names(archive), QStringList({QStringLiteral("one.txt"), QStringLiteral("sub")}));
    }

    void oddNames_data()
    {
        QTest::addColumn<QString>("type");
        QTest::newRow("zip") << QStringLiteral("zip");
        QTest::newRow("7z") << QStringLiteral("7z");
    }
    void oddNames()
    {
        QFETCH(QString, type);
        const QString dir = m_home.filePath(QStringLiteral("odd-") + type);
#ifdef Q_OS_WIN // (no * ? \ in names)
        const QString gone = QStringLiteral("a[1].txt");
        const QStringList odd = {QStringLiteral("-x.txt"), gone, QStringLiteral("a1.txt"), QStringLiteral("100%.txt"), QStringLiteral("@list")};
#else
        const QString gone = QStringLiteral("a*b.txt");
        const QStringList odd = {QStringLiteral("-x.txt"),  QStringLiteral("a[1].txt"), QStringLiteral("a1.txt"),       gone,
                                 QStringLiteral("aXb.txt"), QStringLiteral("q?.txt"),   QStringLiteral("back\\sl.txt"), QStringLiteral("@list")};
#endif
        for (const QString &name : odd)
            write(dir + QStringLiteral("/in/") + name, "this is " + name.toUtf8());
        const QString archive = dir + QStringLiteral("/odd.") + type;
        QCOMPARE(run(dir + QStringLiteral("/in"), QStringLiteral("7z"), {QStringLiteral("a"), QStringLiteral("-t") + type, QStringLiteral("-spd"), archive, QStringLiteral(".")}), 0);
        QStringList expected = odd;
        expected.sort();
        QCOMPARE(names(archive), expected);
        for (const QString &name : odd) {
            QString error;
            QCOMPARE(get(inArchive(archive, name), &error), QByteArray("this is " + name.toUtf8()));
            QCOMPARE(error, QString());
        }
        // one file goes in, one goes out, one gets another name
        QTest::qSleep(1100); // the worker looks at the archive's time
        KIO::StoredTransferJob *put = KIO::storedPut(QByteArray("new one"), inArchive(archive, QStringLiteral("-new.txt")), -1, KIO::HideProgressInfo);
        QVERIFY2(put->exec(), qPrintable(put->errorString()));
        KIO::SimpleJob *del = KIO::file_delete(inArchive(archive, gone), KIO::HideProgressInfo);
        QVERIFY2(del->exec(), qPrintable(del->errorString()));
        KIO::SimpleJob *rename = KIO::rename(inArchive(archive, QStringLiteral("-x.txt")), inArchive(archive, QStringLiteral("-y.txt")), KIO::HideProgressInfo);
        QVERIFY2(rename->exec(), qPrintable(rename->errorString()));
        expected.removeAll(gone);
        expected.removeAll(QStringLiteral("-x.txt"));
        expected << QStringLiteral("-new.txt") << QStringLiteral("-y.txt");
        expected.sort();
        QCOMPARE(names(archive), expected);
        QCOMPARE(get(inArchive(archive, QStringLiteral("-new.txt"))), QByteArray("new one"));
        QCOMPARE(get(inArchive(archive, QStringLiteral("-y.txt"))), QByteArray("this is -x.txt"));
    }

#ifdef Q_OS_WIN // (KIO's own worker "tar" reads them on Linux)
    void compressedTar_data()
    {
        QTest::addColumn<QString>("how");
        QTest::newRow("tar.gz") << QStringLiteral("-tgzip");
        QTest::newRow("tar.xz") << QStringLiteral("-txz");
        QTest::newRow("tar.bz2") << QStringLiteral("-tbzip2");
    }
    void compressedTar()
    {
        QFETCH(QString, how);
        const QString type = QString::fromLatin1(QTest::currentDataTag());
        const QString dir = m_home.filePath(QStringLiteral("tars-") + type);
        const QString umlauts = QString::fromUtf8("Größe & 日本.txt");
        write(dir + QStringLiteral("/in/one.txt"), "one");
        write(dir + QStringLiteral("/in/sub/") + umlauts, "two\r\n");
        const QString archive = dir + QStringLiteral("/box.") + type;
        QCOMPARE(run(dir + QStringLiteral("/in"), QStringLiteral("7z"), {QStringLiteral("a"), QStringLiteral("-ttar"), dir + QStringLiteral("/box.tar"), QStringLiteral(".")}), 0);
        QCOMPARE(run(dir, QStringLiteral("7z"), {QStringLiteral("a"), how, archive, QStringLiteral("box.tar")}), 0);
        QCOMPARE(names(archive), QStringList({QStringLiteral("one.txt"), QStringLiteral("sub")}));
        QCOMPARE(names(archive + QStringLiteral("/sub")), QStringList{umlauts});
        QString error;
        QCOMPARE(get(inArchive(archive, QStringLiteral("sub/") + umlauts), &error), QByteArray("two\r\n"));
        QCOMPARE(error, QString());
        KIO::SimpleJob *del = KIO::file_delete(inArchive(archive, QStringLiteral("one.txt")), KIO::HideProgressInfo);
        QVERIFY(!del->exec()); // only read
        QCOMPARE(names(archive), QStringList({QStringLiteral("one.txt"), QStringLiteral("sub")}));
    }
#endif

    void password_data()
    {
        QTest::addColumn<QStringList>("how");
        QTest::addColumn<QString>("type");
        QTest::newRow("zip") << QStringList{QStringLiteral("-tzip")} << QStringLiteral("zip");
        QTest::newRow("7z") << QStringList{QStringLiteral("-t7z")} << QStringLiteral("7z");
        QTest::newRow("7z, the names too") << QStringList{QStringLiteral("-t7z"), QStringLiteral("-mhe=on")} << QStringLiteral("names.7z");
    }
    void password()
    {
        QFETCH(QStringList, how);
        QFETCH(QString, type);
        const bool namesToo = how.contains(QStringLiteral("-mhe=on"));
        const QString dir = m_home.filePath(QStringLiteral("secret-") + type);
        const QString plain = QString::fromUtf8("Übersicht (März).txt");
        write(dir + QStringLiteral("/in/a.txt"), "under lock");
        write(dir + QStringLiteral("/in/") + plain, "also under lock");
        const QString archive = dir + QStringLiteral("/secret.") + type;
        const QString file = QFileInfo(archive).fileName();
        QCOMPARE(run(dir + QStringLiteral("/in"), QStringLiteral("7z"),
                     QStringList{QStringLiteral("a"), QStringLiteral("-p") + Right} + how + QStringList{archive, QStringLiteral(".")}), 0);
#ifndef Q_OS_WIN
        QFile::remove(m_home.filePath(QStringLiteral("commands")));
#endif

        // the archive opens without a question when its names can be read, and Cancel is one Cancel
        m_passwords.questions.clear();
        int code = 0;
        if (namesToo) {
            QCOMPARE(names(archive, &code), QStringList());
            QCOMPARE(code, int(KIO::ERR_USER_CANCELED));
            QCOMPARE(m_passwords.questions, QStringList{file});
            m_passwords.answers = QStringList{QStringLiteral("not-it"), Right};
        }
        QCOMPARE(names(archive, &code), QStringList({QStringLiteral("a.txt"), plain}));
        QCOMPARE(code, 0);
        QCOMPARE(m_passwords.questions, namesToo ? QStringList({file, file, file + QStringLiteral(" after not-it")}) : QStringList());

        QString error;
        if (!namesToo) {
            // a thumbnail asks nothing
            m_passwords.notAsked = 0;
            get(inArchive(archive, QStringLiteral("a.txt")), &error, false);
            QVERIFY2(error.contains(file), qPrintable(error));
            QCOMPARE(m_passwords.notAsked, 1);
            // reading a file asks: Cancel, then a wrong password, then the right one
            QCOMPARE(get(inArchive(archive, QStringLiteral("a.txt")), &error, true, &code), QByteArray());
            QCOMPARE(code, int(KIO::ERR_USER_CANCELED));
            QCOMPARE(m_passwords.questions, QStringList{file});
            m_passwords.questions.clear();
            m_passwords.answers = QStringList{QStringLiteral("not-it"), Right};
        }
        QCOMPARE(get(inArchive(archive, QStringLiteral("a.txt")), &error), QByteArray("under lock"));
        QCOMPARE(error, QString());
        if (!namesToo)
            QCOMPARE(m_passwords.questions, QStringList({file, file + QStringLiteral(" after not-it")}));
        m_passwords.questions.clear();
        QCOMPARE(get(inArchive(archive, plain), &error), QByteArray("also under lock"));
        QCOMPARE(m_passwords.questions, QStringList()); // the worker knows it now

        QTest::qSleep(1100);
        KIO::StoredTransferJob *put = KIO::storedPut(QByteArray("added"), inArchive(archive, QStringLiteral("b.txt")), -1, KIO::HideProgressInfo);
        QVERIFY2(put->exec(), qPrintable(put->errorString()));
        m_passwords.answers = QStringList{Right}; // the archive is another one now
        QCOMPARE(get(inArchive(archive, QStringLiteral("b.txt")), &error), QByteArray("added"));
        m_passwords.answers.clear();
#ifndef Q_OS_WIN
        QVERIFY(!commands().isEmpty());
        QVERIFY2(!commands().contains(Right.toUtf8()), commands().constData());
#endif

        // what was added is locked as well
        QProcess list;
        list.start(QStringLiteral("7z"), {QStringLiteral("l"), QStringLiteral("-slt"), QStringLiteral("-p") + Right, archive, QStringLiteral("b.txt")});
        list.waitForFinished(10000);
        QVERIFY(list.readAllStandardOutput().contains("Encrypted = +"));
    }

    void someProtected()
    {
        // the first file can be read by anybody, the second one not; and a name is only a name
        const QString dir = m_home.filePath(QStringLiteral("some"));
        write(dir + QStringLiteral("/a.txt"), "open");
        write(dir + QStringLiteral("/b.txt"), "locked");
        write(dir + QStringLiteral("/enter password.txt"), "a name");
        for (const QString &type : {QStringLiteral("zip"), QStringLiteral("7z")}) {
            const QString archive = dir + QStringLiteral("/some.") + type;
            const QString format = QStringLiteral("-t") + type;
            QCOMPARE(run(dir, QStringLiteral("7z"), {QStringLiteral("a"), format, archive, QStringLiteral("a.txt"), QStringLiteral("enter password.txt")}), 0);
            m_passwords.questions.clear();
            m_passwords.answers.clear();
            QCOMPARE(get(inArchive(archive, QStringLiteral("enter password.txt"))), QByteArray("a name"));
            QCOMPARE(m_passwords.questions, QStringList());
            QCOMPARE(run(dir, QStringLiteral("7z"), {QStringLiteral("a"), format, QStringLiteral("-p") + Right, archive, QStringLiteral("b.txt")}), 0);
            QTest::qSleep(1100);
            m_passwords.answers = QStringList{Right};
            QString error;
            QCOMPARE(get(inArchive(archive, QStringLiteral("b.txt")), &error), QByteArray("locked"));
            QCOMPARE(error, QString());
            QCOMPARE(m_passwords.questions, QStringList{QFileInfo(archive).fileName()});
        }
    }

    void twoPackages()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("dpkg-deb")).isEmpty())
            QSKIP("dpkg-deb is not there");
        QStringList packages;
        for (const QString &name : {QStringLiteral("one"), QStringLiteral("two")}) {
            const QString root = m_home.filePath(QStringLiteral("deb/") + name);
            write(root + QStringLiteral("/DEBIAN/control"),
                  "Package: " + name.toUtf8() + "\nVersion: 1.0\nArchitecture: all\nMaintainer: T <t@example.invalid>\nDescription: d\n");
            write(root + QStringLiteral("/usr/share/test/data.txt"), "of package " + name.toUtf8() + QByteArray(3000000, name.at(0).toLatin1()));
            packages << root + QStringLiteral(".deb");
            QCOMPARE(run(m_home.path(), QStringLiteral("dpkg-deb"), {QStringLiteral("--root-owner-group"), QStringLiteral("--build"), root, packages.last()}), 0);
        }
        // both at once: two workers, in the same second
        QList<KIO::StoredTransferJob *> jobs;
        int ready = 0;
        for (const QString &package : packages) {
            jobs << KIO::storedGet(inArchive(package, QStringLiteral("usr/share/test/data.txt")), KIO::Reload, KIO::HideProgressInfo);
            jobs.last()->setAutoDelete(false);
            connect(jobs.last(), &KJob::result, this, [&ready]() { ++ready; });
        }
        QTRY_COMPARE_WITH_TIMEOUT(ready, 2, 20000);
        QCOMPARE(jobs.at(0)->data().left(14), QByteArray("of package one"));
        QCOMPARE(jobs.at(1)->data().left(14), QByteArray("of package two"));
        qDeleteAll(jobs);
    }
};

QTEST_GUILESS_MAIN(PaneroKrArcTest)

#include "panerokrarctest.moc"

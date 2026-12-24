/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Archives opened as folders (the krarc worker): every name is a name (review 1-10), a
// password is never on a command line (1-16), two packages opened in the same second keep
// apart (1-11). Runs the built worker in kioslave5 with a home and a session bus of its own.

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <KIO/AuthInfo>
#include <KIO/CopyJob>
#include <KIO/DeleteJob>
#include <KIO/ListJob>
#include <KIO/SimpleJob>
#include <KIO/StoredTransferJob>

/// Answers the worker instead of KDE's password server: always the same password.
class PasswordServer : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KPasswdServer")
public:
    QString password;
public Q_SLOTS:
    qlonglong checkAuthInfoAsync(const KIO::AuthInfo &info, qlonglong, qlonglong)
    {
        KIO::AuthInfo known = info;
        known.password = password;
        known.setModified(true);
        const qlonglong id = ++m_id;
        QMetaObject::invokeMethod(this, [this, id, known]() { Q_EMIT checkAuthInfoAsyncResult(id, 1, known); }, Qt::QueuedConnection);
        return id;
    }
    void addAuthInfo(const KIO::AuthInfo &, qlonglong) {}
Q_SIGNALS:
    void checkAuthInfoAsyncResult(qlonglong requestId, qlonglong seqNr, const KIO::AuthInfo &info);

private:
    qlonglong m_id = 0;
};

class PaneroKrArcTest : public QObject
{
    Q_OBJECT
private:
    QTemporaryDir m_home;
    QProcess m_bus;
    PasswordServer m_passwords;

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
    static QByteArray get(const QUrl &url, QString *error = nullptr)
    {
        KIO::StoredTransferJob *job = KIO::storedGet(url, KIO::Reload, KIO::HideProgressInfo);
        const bool ok = job->exec();
        if (error)
            *error = ok ? QString() : QStringLiteral("%1 %2").arg(job->error()).arg(job->errorString());
        return job->data();
    }
    static QStringList names(const QString &archive)
    {
        QStringList result;
        KIO::ListJob *job = KIO::listDir(inArchive(archive, QString()), KIO::HideProgressInfo);
        connect(job, &KIO::ListJob::entries, [&result](KIO::Job *, const KIO::UDSEntryList &list) {
            for (const KIO::UDSEntry &entry : list)
                result << entry.stringValue(KIO::UDSEntry::UDS_NAME);
        });
        job->exec();
        result.removeAll(QStringLiteral("."));
        result.sort();
        return result;
    }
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

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        for (const char *program : {"7z", "zip", "unzip", "dbus-daemon"}) {
            if (QStandardPaths::findExecutable(QLatin1String(program)).isEmpty())
                QSKIP("7z, zip, unzip or dbus-daemon is not there");
        }
        for (const char *name : {"HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_DATA_HOME", "TMPDIR"}) {
            const QString dir = m_home.filePath(QString::fromLatin1(name).toLower());
            QDir().mkpath(dir);
            qputenv(name, QFile::encodeName(dir));
        }
        write(m_home.filePath(QStringLiteral("xdg_config_home/panerorc")), "[kio_krarc]\nEnableWrite=true\n");
        m_bus.start(QStringLiteral("dbus-daemon"), {QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address")});
        QVERIFY(m_bus.waitForReadyRead(5000));
        qputenv("DBUS_SESSION_BUS_ADDRESS", m_bus.readLine().trimmed());

        spyOn(QStringLiteral("7z"));
        spyOn(QStringLiteral("zip"));
        spyOn(QStringLiteral("unzip"));
        qputenv("PATH", QFile::encodeName(m_home.filePath(QStringLiteral("bin"))) + ':' + qgetenv("PATH"));
        // (the variable: another build's worker, to see the test fail)
        const QString plugins = qEnvironmentVariable("PANERO_TEST_PLUGINS", QStringLiteral(KRARC_PLUGINS));
        qputenv("QT_PLUGIN_PATH", QFile::encodeName(plugins) + ':' + qgetenv("QT_PLUGIN_PATH"));
        QCoreApplication::addLibraryPath(plugins);

        KIO::AuthInfo::registerMetaTypes();
        QVERIFY(QDBusConnection::sessionBus().registerObject(QStringLiteral("/modules/kpasswdserver"), &m_passwords,
                                                             QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals));
        QVERIFY(QDBusConnection::sessionBus().registerService(QStringLiteral("org.kde.kpasswdserver")));
        m_passwords.password = QStringLiteral("pass-word-17");
    }
    void cleanupTestCase()
    {
        m_bus.kill();
        m_bus.waitForFinished();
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
        const QStringList odd = {QStringLiteral("-x.txt"),  QStringLiteral("a[1].txt"), QStringLiteral("a1.txt"),       QStringLiteral("a*b.txt"),
                                 QStringLiteral("aXb.txt"), QStringLiteral("q?.txt"),   QStringLiteral("back\\sl.txt"), QStringLiteral("@list")};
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
        KIO::SimpleJob *del = KIO::file_delete(inArchive(archive, QStringLiteral("a*b.txt")), KIO::HideProgressInfo);
        QVERIFY2(del->exec(), qPrintable(del->errorString()));
        KIO::SimpleJob *rename = KIO::rename(inArchive(archive, QStringLiteral("-x.txt")), inArchive(archive, QStringLiteral("-y.txt")), KIO::HideProgressInfo);
        QVERIFY2(rename->exec(), qPrintable(rename->errorString()));
        expected.removeAll(QStringLiteral("a*b.txt"));
        expected.removeAll(QStringLiteral("-x.txt"));
        expected << QStringLiteral("-new.txt") << QStringLiteral("-y.txt");
        expected.sort();
        QCOMPARE(names(archive), expected);
        QCOMPARE(get(inArchive(archive, QStringLiteral("-new.txt"))), QByteArray("new one"));
        QCOMPARE(get(inArchive(archive, QStringLiteral("-y.txt"))), QByteArray("this is -x.txt"));
    }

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
        const QString dir = m_home.filePath(QStringLiteral("secret-") + type);
        const QString plain = QString::fromUtf8("Übersicht (März).txt");
        write(dir + QStringLiteral("/in/a.txt"), "under lock");
        write(dir + QStringLiteral("/in/") + plain, "also under lock");
        const QString archive = dir + QStringLiteral("/secret.") + type;
        QCOMPARE(run(dir + QStringLiteral("/in"), QStringLiteral("7z"),
                     QStringList{QStringLiteral("a"), QStringLiteral("-p") + m_passwords.password} + how + QStringList{archive, QStringLiteral(".")}), 0);
        QFile::remove(m_home.filePath(QStringLiteral("commands")));

        QCOMPARE(names(archive), QStringList({QStringLiteral("a.txt"), plain}));
        QString error;
        QCOMPARE(get(inArchive(archive, QStringLiteral("a.txt")), &error), QByteArray("under lock"));
        QCOMPARE(error, QString());
        QCOMPARE(get(inArchive(archive, plain), &error), QByteArray("also under lock"));
        QTest::qSleep(1100);
        KIO::StoredTransferJob *put = KIO::storedPut(QByteArray("added"), inArchive(archive, QStringLiteral("b.txt")), -1, KIO::HideProgressInfo);
        QVERIFY2(put->exec(), qPrintable(put->errorString()));
        QCOMPARE(get(inArchive(archive, QStringLiteral("b.txt")), &error), QByteArray("added"));
        QVERIFY(!commands().isEmpty());
        QVERIFY2(!commands().contains(m_passwords.password.toUtf8()), commands().constData());

        // what was added is locked as well
        QProcess list;
        list.start(QStringLiteral("7z"), {QStringLiteral("l"), QStringLiteral("-slt"), QStringLiteral("-p") + m_passwords.password, archive, QStringLiteral("b.txt")});
        list.waitForFinished(10000);
        QVERIFY(list.readAllStandardOutput().contains("Encrypted = +"));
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

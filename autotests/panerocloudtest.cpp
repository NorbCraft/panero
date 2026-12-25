/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerobisync.h"
#include "panerocloud.h"
#include "panerocloudrevoke.h"
#include "panerocloudsetup.h"
#include "panerocloudutils.h"
#include "panerorcclient.h"
#include "panerorclone.h"
#include "paneroslowpaths.h"

#include <QDir>
#include <QMimeDatabase>
#include <QHostAddress>
#include <QJsonObject>
#include <QTcpServer>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QElapsedTimer>
#include <QThread>

#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>
#include <atomic>
#include <thread>
#include <unistd.h>

using namespace PaneroCloudUtils;

class PaneroCloudTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void parseListRemotes_data();
    void parseListRemotes();
    void sanitizeRemoteName_data();
    void sanitizeRemoteName();
    void uniqueRemoteName();
    void buildServerUrl_data();
    void buildServerUrl();
    void serverPersistence();
    void remoteLabels();
    void localCacheCheck();
    void cloudServerEntries();
    void parseMountInfo();
    void parseAuthUrl();
    void rcloneErrorSummary();
    void mountBaseDir();
    void versions();
    void encryptedConfigDetection();
    void redaction();
    void pcloudHosts();
    void iniAndDump();
    void oneDriveScopes();
    void passwordsAndAddresses();
    void offlineCacheFiles();
    void revokeRequests();
    void identityRequests();
    void oneDriveMainDrive();
    void callbackPort();
    void slowPaths();
    void cacheMeta();
    void rcProtocol();
    void folderCache();
    void bisyncCompare();
    void bisyncAnswers_data();
    void bisyncAnswers();
    void bisyncArguments();
    void bisyncLists();
    void releasedCopies();
    void filesOpenThroughRclone();
    void notesThatAreBeingWritten();
    void baseFolderIsReadOnly();
    void connectingNeverSticks();
    void cancelWhileRcloneIsAsked();

private:
    PaneroCloud::Entry drive(const QString &name, const QString &type, const QByteArray &option);
    QTemporaryDir m_tmp;
};

void PaneroCloudTest::initTestCase()
{
    QVERIFY(m_tmp.isValid());
    // never touch the real HOME / config / rclone config
    const QString root = m_tmp.path();
    for (const char *d : {"home", "config", "cache", "data", "run"})
        QDir().mkpath(root + QLatin1Char('/') + QLatin1String(d));
    QFile::setPermissions(root + QStringLiteral("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("HOME", QFile::encodeName(root + QStringLiteral("/home")));
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(root + QStringLiteral("/config")));
    qputenv("XDG_CACHE_HOME", QFile::encodeName(root + QStringLiteral("/cache")));
    qputenv("XDG_DATA_HOME", QFile::encodeName(root + QStringLiteral("/data")));
    qputenv("XDG_RUNTIME_DIR", QFile::encodeName(root + QStringLiteral("/run")));
    qputenv("RCLONE_CONFIG", QFile::encodeName(root + QStringLiteral("/rclone.conf")));
}

void PaneroCloudTest::cleanupTestCase()
{
    // before the temporary directory goes away
    PaneroCloud::instance()->unmountAll();
    // Panero leaves it read-only: the temporary folder could not be removed
    QFile::setPermissions(PaneroCloudUtils::mountBaseDir(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}


void PaneroCloudTest::parseListRemotes_data()
{
    QTest::addColumn<QString>("output");
    QTest::addColumn<QStringList>("names");
    QTest::addColumn<QStringList>("types");
    QTest::newRow("empty") << QString() << QStringList() << QStringList();
    QTest::newRow("long") << QStringLiteral("My Disk: local\nmem1:    memory\nwd:      webdav\n")
                          << QStringList{QStringLiteral("My Disk"), QStringLiteral("mem1"), QStringLiteral("wd")}
                          << QStringList{QStringLiteral("local"), QStringLiteral("memory"), QStringLiteral("webdav")};
    QTest::newRow("plain") << QStringLiteral("gdrive:\n\n  onedrive:\n") << QStringList{QStringLiteral("gdrive"), QStringLiteral("onedrive")}
                           << QStringList{QString(), QString()};
    QTest::newRow("garbage") << QStringLiteral(":nothing\nno colon\n") << QStringList() << QStringList();
}

void PaneroCloudTest::parseListRemotes()
{
    QFETCH(QString, output);
    QFETCH(QStringList, names);
    QFETCH(QStringList, types);
    const auto remotes = PaneroCloudUtils::parseListRemotes(output);
    QStringList gotNames, gotTypes;
    for (const auto &r : remotes) {
        gotNames << r.name;
        gotTypes << r.type;
    }
    QCOMPARE(gotNames, names);
    QCOMPARE(gotTypes, types);
}

void PaneroCloudTest::sanitizeRemoteName_data()
{
    QTest::addColumn<QString>("label");
    QTest::addColumn<QString>("name");
    QTest::newRow("spaces") << QStringLiteral("Google Drive") << QStringLiteral("GoogleDrive");
    QTest::newRow("slash") << QStringLiteral("Nextcloud / WebDAV") << QStringLiteral("NextcloudWebDAV");
    QTest::newRow("accents") << QStringLiteral("Résumé Drive") << QStringLiteral("ResumeDrive");
    QTest::newRow("leading") << QStringLiteral("-.my-drive.1") << QStringLiteral("my-drive.1");
    QTest::newRow("nothing") << QStringLiteral("!!! ???") << QStringLiteral("Cloud");
    QTest::newRow("colon") << QStringLiteral("a:b") << QStringLiteral("ab");
}

void PaneroCloudTest::sanitizeRemoteName()
{
    QFETCH(QString, label);
    QFETCH(QString, name);
    QCOMPARE(PaneroCloudUtils::sanitizeRemoteName(label), name);
    QVERIFY(PaneroCloudUtils::isValidRemoteName(name));
}

void PaneroCloudTest::uniqueRemoteName()
{
    const QStringList existing{QStringLiteral("GoogleDrive"), QStringLiteral("GoogleDrive2")};
    QCOMPARE(PaneroCloudUtils::uniqueRemoteName(QStringLiteral("Google Drive"), existing), QStringLiteral("GoogleDrive3"));
    QCOMPARE(PaneroCloudUtils::uniqueRemoteName(QStringLiteral("OneDrive"), existing), QStringLiteral("OneDrive"));
    QVERIFY(!PaneroCloudUtils::isValidRemoteName(QStringLiteral("bad-name!")));
    QVERIFY(!PaneroCloudUtils::isValidRemoteName(QStringLiteral("-x")));
    QVERIFY(PaneroCloudUtils::isValidRemoteName(QStringLiteral("My Disk")));
}

void PaneroCloudTest::buildServerUrl_data()
{
    QTest::addColumn<QString>("scheme");
    QTest::addColumn<QString>("host");
    QTest::addColumn<int>("port");
    QTest::addColumn<QString>("folder");
    QTest::addColumn<QString>("user");
    QTest::addColumn<QString>("expected");
    QTest::newRow("sftp") << "sftp" << "nas.local" << 0 << "" << "" << "sftp://nas.local/";
    QTest::newRow("sftp-port-user") << "sftp" << " nas.local " << 2222 << "home/me" << "me" << "sftp://me@nas.local:2222/home/me";
    QTest::newRow("smb-share") << "smb" << "192.168.1.10" << 0 << "/Public/Photos" << "" << "smb://192.168.1.10/Public/Photos";
    QTest::newRow("host-port-path") << "ftp" << "ftp.example.com:2121/pub" << 0 << "" << "" << "ftp://ftp.example.com:2121/pub";
    QTest::newRow("user-at-host") << "sftp" << "bob@server" << 0 << "" << "" << "sftp://bob@server/";
    QTest::newRow("pasted-url") << "webdavs" << "https://cloud.example.com/remote.php/dav/files/u/" << 0 << "" << ""
                                << "webdavs://cloud.example.com/remote.php/dav/files/u/";
    QTest::newRow("pasted-password-dropped") << "webdavs" << "https://u:secret@cloud.example.com:8443/dav" << 0 << "" << ""
                                             << "webdavs://u@cloud.example.com:8443/dav";
    // review 2-11: the password became a part of the user name, was saved and shown
    QTest::newRow("password-without-scheme") << "sftp" << "anna:Secret123@nas.local/share" << 0 << "" << "" << "sftp://anna@nas.local/share";
    QTest::newRow("password-with-port") << "sftp" << "anna:Secret123@nas.local:2222" << 0 << "" << "" << "sftp://anna@nas.local:2222/";
    QTest::newRow("password-with-at") << "webdavs" << "https://anna:p@ssw@cloud.example.com/dav" << 0 << "" << "" << "webdavs://anna@cloud.example.com/dav";
    QTest::newRow("at-in-the-folder") << "webdavs" << "https://cloud.example.com:8443/~anna@home/dav" << 0 << "" << ""
                                      << "webdavs://cloud.example.com:8443/~anna@home/dav";
    QTest::newRow("ipv6") << "sftp" << "[fe80::1]:22" << 0 << "" << "" << "sftp://[fe80::1]:22/";
    QTest::newRow("folder-overrides") << "webdav" << "host/a" << 0 << "b" << "" << "webdav://host/b";
    QTest::newRow("empty") << "sftp" << "  " << 0 << "" << "" << "";
}

void PaneroCloudTest::buildServerUrl()
{
    QFETCH(QString, scheme);
    QFETCH(QString, host);
    QFETCH(int, port);
    QFETCH(QString, folder);
    QFETCH(QString, user);
    QFETCH(QString, expected);
    const QUrl url = PaneroCloudUtils::buildServerUrl(scheme, host, port, folder, user);
    QCOMPARE(url.toString(), expected);
    QVERIFY(url.password().isEmpty());
}

void PaneroCloudTest::serverPersistence()
{
    const QString file = m_tmp.path() + QStringLiteral("/persist-rc");
    {
        KSharedConfigPtr cfg = KSharedConfig::openConfig(file, KConfig::SimpleConfig);
        KConfigGroup g(cfg, "Panero Cloud");
        QUrl withPass(QStringLiteral("sftp://me:hunter2@nas.local/home"));
        writeServers(g, {{withPass, QStringLiteral("NAS")}, {QUrl(QStringLiteral("smb://box/share")), QString()}});
    }
    QFile f(file);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray content = f.readAll();
    QVERIFY(!content.contains("hunter2"));
    QVERIFY(content.contains("[Panero Cloud]"));

    KSharedConfigPtr cfg = KSharedConfig::openConfig(file, KConfig::SimpleConfig);
    const auto servers = readServers(KConfigGroup(cfg, "Panero Cloud"));
    QCOMPARE(servers.count(), 2);
    QCOMPARE(servers.at(0).url.toString(), QStringLiteral("sftp://me@nas.local/home"));
    QCOMPARE(servers.at(0).label, QStringLiteral("NAS"));
    QCOMPARE(servers.at(1).label, QStringLiteral("box (share)")); // default label
}

void PaneroCloudTest::remoteLabels()
{
    KSharedConfigPtr cfg = KSharedConfig::openConfig(m_tmp.path() + QStringLiteral("/labels-rc"), KConfig::SimpleConfig);
    KConfigGroup g(cfg, "Panero Cloud");
    QCOMPARE(remoteLabel(g, QStringLiteral("GoogleDrive")), QStringLiteral("GoogleDrive"));
    setRemoteLabel(g, QStringLiteral("GoogleDrive"), QStringLiteral("Google Drive"));
    setRemoteLabel(g, QStringLiteral("OneDrive"), QStringLiteral("Work"));
    QCOMPARE(remoteLabel(g, QStringLiteral("GoogleDrive")), QStringLiteral("Google Drive"));
    setRemoteLabel(g, QStringLiteral("GoogleDrive"), QString());
    QCOMPARE(remoteLabel(g, QStringLiteral("GoogleDrive")), QStringLiteral("GoogleDrive"));
    QCOMPARE(remoteLabel(g, QStringLiteral("OneDrive")), QStringLiteral("Work"));
}

void PaneroCloudTest::cloudServerEntries()
{
    PaneroCloud *cloud = PaneroCloud::instance();
    cloud->setConfig(KSharedConfig::openConfig(m_tmp.path() + QStringLiteral("/cloud-rc"), KConfig::SimpleConfig));
    QSignalSpy changed(cloud, &PaneroCloud::entriesChanged);
    const PaneroCloud::Entry e = cloud->addServer(QUrl(QStringLiteral("webdavs://dav.example.com/files")), QStringLiteral("Files"));
    QVERIFY(changed.count() >= 1);
    QVERIFY(e.isServer());
    QCOMPARE(e.label, QStringLiteral("Files"));
    QCOMPARE(cloud->urlFor(e), QUrl(QStringLiteral("webdavs://dav.example.com/files")));
    // same url again: relabel, no duplicate
    cloud->addServer(QUrl(QStringLiteral("webdavs://dav.example.com/files")), QStringLiteral("My Files"));
    int servers = 0;
    for (const auto &x : cloud->entries())
        servers += x.isServer() ? 1 : 0;
    QCOMPARE(servers, 1);
    QCOMPARE(cloud->entry(e.id).label, QStringLiteral("My Files"));
    QVERIFY(cloud->removeEntry(cloud->entry(e.id)));
    QVERIFY(cloud->entry(e.id).id.isEmpty());
}

// Quick View shows a cloud file at once when it is already completely in the
// drive's local cache (D-024): a sparse (partly downloaded) or stale file is not
void PaneroCloudTest::localCacheCheck()
{
    if (!PaneroCloud::rcloneAvailable())
        QSKIP("rclone not available");
    QDir().mkpath(PaneroRclone::configDir());
    QFile conf(PaneroRclone::configPath());
    QVERIFY(conf.open(QIODevice::WriteOnly | QIODevice::Truncate));
    conf.write(QByteArray("[TestDrive]\ntype = alias\nremote = ") + QFile::encodeName(m_tmp.path()) + "\n");
    conf.close();
    PaneroCloud *cloud = PaneroCloud::instance();
    QVERIFY(cloud->refreshNow(10000));
    const QString cache = PaneroRclone::cacheDir(QStringLiteral("TestDrive")) + QStringLiteral("/vfs/TestDrive/Docs");
    QVERIFY(QDir().mkpath(cache));
    QFile full(cache + QStringLiteral("/full.txt"));
    QVERIFY(full.open(QIODevice::WriteOnly));
    full.write(QByteArray(5000, 'x'));
    full.close();
    QFile part(cache + QStringLiteral("/part.bin"));
    QVERIFY(part.open(QIODevice::WriteOnly));
    part.write(QByteArray(1000, 'y'));
    QVERIFY(part.resize(400000)); // the rest is a hole: not downloaded yet
    part.close();
    const QString mount = PaneroCloudUtils::mountBaseDir() + QStringLiteral("/TestDrive/Docs");
    QVERIFY(PaneroSlowPaths::isAvailableLocally(mount + QStringLiteral("/full.txt"), 5000));
    QVERIFY(!PaneroSlowPaths::isAvailableLocally(mount + QStringLiteral("/full.txt"), 4999)); // changed in the cloud
    QVERIFY(!PaneroSlowPaths::isAvailableLocally(mount + QStringLiteral("/part.bin"), 400000));
    QVERIFY(!PaneroSlowPaths::isAvailableLocally(mount + QStringLiteral("/missing.txt"), 10));
    QVERIFY(!PaneroSlowPaths::isAvailableLocally(m_tmp.path() + QStringLiteral("/elsewhere.txt"), 10));
    QFile::remove(PaneroRclone::configPath());
    cloud->refreshNow(10000);
}

void PaneroCloudTest::parseMountInfo()
{
    const QByteArray info = "22 1 8:2 / / rw,relatime shared:1 - ext4 /dev/sda2 rw\n"
                            "90 22 0:50 / /run/user/1000/panero-cloud/My\\040Disk rw,nosuid,nodev - fuse.rclone My\\040Disk: rw\n";
    const QStringList points = PaneroCloudUtils::parseMountInfo(info);
    QCOMPARE(points, (QStringList{QStringLiteral("/"), QStringLiteral("/run/user/1000/panero-cloud/My Disk")}));
}

void PaneroCloudTest::parseAuthUrl()
{
    // verbatim rclone 1.60.1 output of `rclone config create gd drive` (stderr, not a tty)
    const QString out = QStringLiteral(
        "<5>NOTICE: Config file \"/tmp/x/rclone.conf\" not found - using defaults\n"
        "<5>NOTICE: If your browser doesn't open automatically go to the following link: "
        "http://127.0.0.1:53682/auth?state=-cUpCJDmlVNS6jQ6R2YFmA\n"
        "<5>NOTICE: Log in and authorize rclone for access\n"
        "<5>NOTICE: Waiting for code...\n");
    QCOMPARE(PaneroCloudUtils::parseAuthUrl(out), QUrl(QStringLiteral("http://127.0.0.1:53682/auth?state=-cUpCJDmlVNS6jQ6R2YFmA")));
    QVERIFY(!PaneroCloudUtils::parseAuthUrl(QStringLiteral("nothing here")).isValid());
    // only rclone's own loopback helper is accepted
    QVERIFY(!PaneroCloudUtils::parseAuthUrl(QStringLiteral("go to the following link: https://evil.example/auth?state=abcdefghij")).isValid());
    QVERIFY(!PaneroCloudUtils::parseAuthUrl(QStringLiteral("following link: http://localhost:53682/auth?state=abcdefghij")).isValid());
    QVERIFY(!PaneroCloudUtils::parseAuthUrl(QStringLiteral("following link: http://127.0.0.1:53683/auth?state=abcdefghij")).isValid());
    QVERIFY(!PaneroCloudUtils::parseAuthUrl(QStringLiteral("following link: http://127.0.0.1:53682/auth?state=abc")).isValid());
    QVERIFY(!PaneroCloudUtils::parseAuthUrl(QStringLiteral("following link: http://127.0.0.1:53682/auth?state=abcdefghij@evil.example")).isValid());
}

void PaneroCloudTest::rcloneErrorSummary()
{
    // verbatim rclone 1.60.1 stderr of a failed `rclone lsd` (dates) and of `config create` (levels)
    const QString lsd = QStringLiteral(
        "2026/11/20 19:57:32 ERROR : : error listing: couldn't list files: Propfind \"http://127.0.0.1:9/x/\": dial tcp 127.0.0.1:9: connect: connection refused\n"
        "2026/11/20 19:57:32 Failed to lsd with 2 errors: last error was: couldn't list files: connection refused\n");
    QCOMPARE(PaneroCloudUtils::rcloneErrorLines(lsd, 1), QStringLiteral("Failed to lsd with 2 errors: last error was: couldn't list files: connection refused"));
    QVERIFY(PaneroCloudUtils::rcloneErrorLines(lsd, 3).startsWith(QStringLiteral("error listing: couldn't list files")));
    // the usual ones in the user's words (review 2-15), whatever else stands in the line
    const QStringList usual = {
        lsd,
        QStringLiteral("CRITICAL: Failed to create file system for \"g:\": couldn't find root directory ID: Get \"https://www.googleapis.com/\": couldn't fetch token: "
                       "Post \"https://oauth2.googleapis.com/token\": dial tcp: lookup oauth2.googleapis.com: no such host"),
        QStringLiteral("ERROR : a.jpg: Failed to copy: couldn't fetch token: invalid_grant: maybe token expired? - try refreshing with \"rclone config reconnect g:\""),
        QStringLiteral("ERROR : a.jpg: Failed to copy: googleapi: Error 403: The user's Drive storage quota has been exceeded., storageQuotaExceeded"),
        QStringLiteral("NOTICE: Fatal error: failed to mount FUSE fs: fusermount: mountpoint is not empty; use --allow-non-empty to mount over it"),
        QStringLiteral("ERROR : prior lock file found: /x/p1..p2.lck\nTip: if you're SURE you want to override this safety feature, you can delete the lock file with "
                       "the following command, then try again: rclone deletefile \"/x/p1..p2.lck\""),
        QStringLiteral("ERROR : a.jpg: Failed to copy: write /home/x: no space left on device"),
    };
    QStringList said;
    for (const QString &text : usual) {
        said << PaneroCloudUtils::rcloneErrorSummary(text);
        for (const char *theirs : {"rclone", "Failed", "http", "--", "dial", "/x", "403"})
            QVERIFY2(!said.last().contains(QLatin1String(theirs)), qPrintable(said.last()));
    }
    QVERIFY(said.at(0).startsWith(QStringLiteral("The service cannot be reached")));
    QCOMPARE(said.at(1), said.at(0)); // no network, not a bad sign-in
    QVERIFY(said.at(2).contains(QStringLiteral("does not accept the sign-in")));
    QCOMPARE(said.at(3), QStringLiteral("The cloud drive is full."));
    said.removeDuplicates();
    QCOMPARE(said.size(), usual.size() - 1);
    const QString create = QStringLiteral(
        "<5>NOTICE: Config file \"/tmp/x\" not found - using defaults\n"
        "Error: config name contains invalid characters\nUsage:\n  rclone config create name type\n"
        "<3>ERROR : something broke\n");
    QCOMPARE(PaneroCloudUtils::rcloneErrorSummary(create), QStringLiteral("Error: config name contains invalid characters"));
    QCOMPARE(PaneroCloudUtils::rcloneErrorSummary(QStringLiteral("<5>NOTICE: Waiting for code...\n")), QString());
    QCOMPARE(PaneroCloudUtils::cleanRcloneLogLine(QStringLiteral("<3>ERROR : boom")), QStringLiteral("boom"));
}

void PaneroCloudTest::mountBaseDir()
{
    QCOMPARE(PaneroCloudUtils::mountBaseDir(), m_tmp.path() + QStringLiteral("/run/panero-cloud"));
    QCOMPARE(PaneroCloudUtils::userRcloneConfigPath(), m_tmp.path() + QStringLiteral("/rclone.conf"));
}

void PaneroCloudTest::versions()
{
    QCOMPARE(parseRcloneVersion(QStringLiteral("rclone v1.76.0\n- os/version: ubuntu 24.04\n")), QStringLiteral("1.76.0"));
    QCOMPARE(parseRcloneVersion(QStringLiteral("rclone v1.60.1-DEV\n")), QStringLiteral("1.60.1"));
    QVERIFY(parseRcloneVersion(QStringLiteral("garbage")).isEmpty());
    QVERIFY(compareVersions(QStringLiteral("1.60.1"), QStringLiteral("1.75.2")) < 0);
    QVERIFY(compareVersions(QStringLiteral("1.75.2"), QStringLiteral("1.75.2")) == 0);
    QVERIFY(compareVersions(QStringLiteral("1.76.0"), QStringLiteral("1.75.2")) > 0);
    QVERIFY(compareVersions(QStringLiteral("1.100.0"), QStringLiteral("1.99.9")) > 0);
}

void PaneroCloudTest::encryptedConfigDetection()
{
    QVERIFY(isEncryptedRcloneConfig("# Encrypted rclone configuration File\n\nRCLONE_ENCRYPT_V0:\nabc"));
    QVERIFY(!isEncryptedRcloneConfig("[gd]\ntype = drive\ntoken = {}\n"));
    QVERIFY(!isEncryptedRcloneConfig(""));
    QVERIFY(!isEncryptedRcloneConfig("# comment\n[x]\nRCLONE_ENCRYPT_V0:\n"));
}

void PaneroCloudTest::redaction()
{
    const QString token = QStringLiteral("{\"access_token\":\"ya29.SECRETVALUE\",\"token_type\":\"Bearer\",\"refresh_token\":\"1//REFRESHSECRET\"}");
    QString r = redactSecrets(QStringLiteral("token = ") + token);
    QVERIFY(!r.contains(QLatin1String("SECRETVALUE")));
    QVERIFY(!r.contains(QLatin1String("REFRESHSECRET")));
    r = redactSecrets(token);
    QVERIFY(!r.contains(QLatin1String("SECRETVALUE")));
    QVERIFY(r.contains(QLatin1String("\"token_type\":\"Bearer\"")));
    r = redactSecrets(QStringLiteral("Authorization: Bearer abc.def-ghi"));
    QVERIFY(!r.contains(QLatin1String("abc.def")));
    r = redactSecrets(QStringLiteral("GET http://127.0.0.1:53682/?code=4/0AXcode&state=xyz123&hostname=api.pcloud.com"));
    QVERIFY(!r.contains(QLatin1String("4/0AXcode")));
    QVERIFY(!r.contains(QLatin1String("xyz123")));
    QVERIFY(r.contains(QLatin1String("hostname=api.pcloud.com")));
    r = redactSecrets(QStringLiteral("[nc]\ntype = webdav\npass = AbCdObscured\nuser = me\n"));
    QVERIFY(!r.contains(QLatin1String("AbCdObscured")));
    QVERIFY(r.contains(QLatin1String("user = me")));
    r = redactSecrets(QStringLiteral("Error: Auth state doesn't match\nDescription: Expecting \"p4jnGXaA5H3\" got \"\""));
    QVERIFY(!r.contains(QLatin1String("p4jnGXaA5H3")));
    // rclone error summaries are redacted too
    QVERIFY(!PaneroCloudUtils::rcloneErrorSummary(QStringLiteral("2026/11/21 ERROR : failed: token = {\"access_token\":\"LEAK\"}\n")).contains(QLatin1String("LEAK")));
}

void PaneroCloudTest::pcloudHosts()
{
    QVERIFY(isAllowedPcloudHost(QStringLiteral("api.pcloud.com")));
    QVERIFY(isAllowedPcloudHost(QStringLiteral("eapi.pcloud.com")));
    QVERIFY(!isAllowedPcloudHost(QStringLiteral("evil.example")));
    QVERIFY(!isAllowedPcloudHost(QStringLiteral("pcloud.com")));
    QVERIFY(!isAllowedPcloudHost(QStringLiteral("api.pcloud.com.evil.example")));
    QVERIFY(!isAllowedPcloudHost(QStringLiteral("evilpcloud.com")));
    QVERIFY(!isAllowedPcloudHost(QStringLiteral("api.pcloud.com/x")));
}

void PaneroCloudTest::iniAndDump()
{
    QCOMPARE(iniValue(QStringLiteral("[p]\ntype = pcloud\nhostname = eapi.pcloud.com\ntoken = XXX\n"), QStringLiteral("hostname")),
             QStringLiteral("eapi.pcloud.com"));
    QVERIFY(iniValue(QStringLiteral("[p]\ntype = pcloud\n"), QStringLiteral("hostname")).isEmpty());
    QJsonObject remotes;
    QJsonObject gd;
    gd.insert(QStringLiteral("type"), QStringLiteral("drive"));
    gd.insert(QStringLiteral("token"), QStringLiteral("{\"access_token\":\"a\"}"));
    gd.insert(QStringLiteral("scope"), QStringLiteral("drive"));
    remotes.insert(QStringLiteral("gd"), gd);
    QJsonObject bad;
    bad.insert(QStringLiteral("type"), QStringLiteral("x\ninjected = 1"));
    remotes.insert(QStringLiteral("bad]name"), bad);
    const QByteArray ini = rcloneIniFromDump(remotes);
    QVERIFY(ini.startsWith("[gd]\ntype = drive\n"));
    QVERIFY(ini.contains("token = {\"access_token\":\"a\"}\n"));
    QVERIFY(!ini.contains("bad]name"));
    QVERIFY(!ini.contains("injected"));
}

void PaneroCloudTest::oneDriveScopes()
{
    QCOMPARE(PaneroCloudUtils::oneDriveScopes(false, false), QStringLiteral("Files.Read Files.ReadWrite offline_access"));
    QCOMPARE(PaneroCloudUtils::oneDriveScopes(true, false), QStringLiteral("Files.Read offline_access"));
    QVERIFY(PaneroCloudUtils::oneDriveScopes(false, true).contains(QLatin1String("Files.ReadWrite.All")));
    QVERIFY(!PaneroCloudUtils::oneDriveScopes(false, true).contains(QLatin1String("Sites")));
    QCOMPARE(PaneroCloudSetup::oauthOptions(QStringLiteral("drive"), true, false), QStringList{QStringLiteral("scope=drive.readonly")});
    QCOMPARE(PaneroCloudSetup::oauthOptions(QStringLiteral("drive"), false, false), QStringList{QStringLiteral("scope=drive")});
    const QStringList od = PaneroCloudSetup::oauthOptions(QStringLiteral("onedrive"), false, false);
    QVERIFY(!od.join(QLatin1Char(' ')).contains(QLatin1String("disable_site_permission"))); // it would widen the scopes
    QCOMPARE(od.size(), 1);
    QVERIFY(od.contains(QStringLiteral("access_scopes=Files.Read Files.ReadWrite offline_access")));
    QVERIFY(PaneroCloudSetup::oauthOptions(QStringLiteral("dropbox"), true, true).isEmpty());
    QVERIFY(PaneroCloudSetup::accessDescription(QStringLiteral("drive"), false, false).contains(QLatin1String("e-mail")));
}

void PaneroCloudTest::passwordsAndAddresses()
{
    QVERIFY(PaneroCloudSetup::passwordProblem(QStringLiteral("good pass")).isEmpty());
    QVERIFY(!PaneroCloudSetup::passwordProblem(QString()).isEmpty());
    QVERIFY(!PaneroCloudSetup::passwordProblem(QStringLiteral(" lead")).isEmpty());
    QVERIFY(!PaneroCloudSetup::passwordProblem(QStringLiteral("trail ")).isEmpty());
    QVERIFY(!PaneroCloudSetup::passwordProblem(QStringLiteral("two\nlines")).isEmpty());
    QCOMPARE(PaneroCloudSetup::webDavAddress(QStringLiteral("cloud.example.com/"), QStringLiteral("nextcloud"), QStringLiteral("anna b")),
             QStringLiteral("https://cloud.example.com/remote.php/dav/files/anna%20b"));
    QCOMPARE(PaneroCloudSetup::webDavAddress(QStringLiteral("https://o.example.com"), QStringLiteral("owncloud"), QStringLiteral("x")),
             QStringLiteral("https://o.example.com/remote.php/webdav"));
    QCOMPARE(PaneroCloudSetup::webDavAddress(QStringLiteral("https://d.example.com/dav"), QStringLiteral("other"), QStringLiteral("x")),
             QStringLiteral("https://d.example.com/dav"));
    // review 2-11: the address is given to rclone on its command line
    for (const char *typed : {"https://anna:Secret123@d.example.com/dav", "anna:Secret123@d.example.com/dav", "https://anna:Sec/ret123@d.example.com/dav"})
        QCOMPARE(PaneroCloudSetup::webDavAddress(QString::fromLatin1(typed), QStringLiteral("other"), QStringLiteral("anna")),
                 QStringLiteral("https://d.example.com/dav"));
    QString user = QStringLiteral("kept"), password;
    QCOMPARE(withoutSignIn(QStringLiteral("https://d.example.com/dav"), &user, &password), QStringLiteral("https://d.example.com/dav"));
    QCOMPARE(user, QStringLiteral("kept"));
    QCOMPARE(withoutSignIn(QStringLiteral("https://anna%40home:p%3Aw@d.example.com"), &user, &password), QStringLiteral("https://d.example.com"));
    QCOMPARE(user, QStringLiteral("anna@home"));
    QCOMPARE(password, QStringLiteral("p:w"));
}

void PaneroCloudTest::offlineCacheFiles()
{
    QCOMPARE(vfsCacheFile(QStringLiteral("/c/gd"), QStringLiteral("gd"), QStringLiteral("Docs/a.txt")), QStringLiteral("/c/gd/vfs/gd/Docs/a.txt"));
    QVERIFY(vfsCacheFile(QStringLiteral("/c/gd"), QStringLiteral("gd"), QStringLiteral("../../etc/passwd")).isEmpty());
    QCOMPARE(aliasCacheSubPath(QStringLiteral("/srv/data/")), QStringLiteral("local/srv/data"));
    QCOMPARE(aliasCacheSubPath(QStringLiteral("gd:Work/Docs")), QStringLiteral("gd/Work/Docs"));
    QCOMPARE(aliasCacheSubPath(QStringLiteral("gd:")), QStringLiteral("gd"));
    // a sparse file (partly downloaded) is not "available"; a full one is
    const QString sparse = m_tmp.path() + QStringLiteral("/sparse.bin");
    QFile f(sparse);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("head");
    QVERIFY(f.resize(4 * 1024 * 1024));
    f.close();
    QVERIFY(!isFullyCached(sparse, 4 * 1024 * 1024));
    const QString full = m_tmp.path() + QStringLiteral("/full.bin");
    QFile g(full);
    QVERIFY(g.open(QIODevice::WriteOnly));
    g.write(QByteArray(300000, 'x'));
    g.close();
    QVERIFY(isFullyCached(full, 300000));
    QVERIFY(!isFullyCached(full, 300001));
    QVERIFY(!isFullyCached(m_tmp.path() + QStringLiteral("/missing"), 1));
    QCOMPARE(safeFileName(QStringLiteral("../x/y")), QStringLiteral("%2E.%2Fx%2Fy"));
    QCOMPARE(safeFileName(QStringLiteral("gd")), QStringLiteral("gd"));
    QCOMPARE(safeFileName(QStringLiteral("..")), QStringLiteral("%2E."));
    QVERIFY(safeFileName(QStringLiteral(".x")) != safeFileName(QStringLiteral("_x")));
    QVERIFY(safeFileName(QStringLiteral("a b")) != safeFileName(QStringLiteral("a_b")));
    QVERIFY(!safeFileName(QStringLiteral("a/b")).contains(QLatin1Char('/')));
}

void PaneroCloudTest::revokeRequests()
{
    using namespace PaneroCloudRevoke;
    QJsonObject gd;
    gd.insert(QStringLiteral("token"), QStringLiteral("{\"access_token\":\"AT\",\"refresh_token\":\"1//RT\"}"));
    Request r;
    QVERIFY(buildRequest(QStringLiteral("drive"), gd, QString(), &r));
    QCOMPARE(r.url, QUrl(QStringLiteral("https://oauth2.googleapis.com/revoke")));
    QCOMPARE(r.method, QByteArray("POST"));
    QCOMPARE(r.body, QByteArray("token=1%2F%2FRT"));

    QVERIFY(buildRequest(QStringLiteral("dropbox"), gd, QString(), &r));
    QCOMPARE(r.url, QUrl(QStringLiteral("https://api.dropboxapi.com/2/auth/token/revoke")));
    QVERIFY(r.headers.contains(qMakePair(QByteArrayLiteral("Authorization"), QByteArrayLiteral("Bearer AT"))));
    QVERIFY(r.headers.contains(qMakePair(QByteArrayLiteral("Content-Type"), QByteArrayLiteral("application/json"))));
    QCOMPARE(r.body, QByteArray("null"));

    QVERIFY(buildRequest(QStringLiteral("box"), gd, QStringLiteral("BOXSECRET"), &r));
    QCOMPARE(r.url, QUrl(QStringLiteral("https://api.box.com/oauth2/revoke")));
    QVERIFY(r.body.contains("client_id=d0374ba6pgmaguie02ge15sv1mllndho"));
    QVERIFY(r.body.contains("client_secret=BOXSECRET"));
    QVERIFY(r.body.contains("token=1%2F%2FRT"));
    QVERIFY(!buildRequest(QStringLiteral("box"), gd, QString(), &r)); // no secret, no request

    QJsonObject pc = gd;
    QVERIFY(buildRequest(QStringLiteral("pcloud"), pc, QString(), &r));
    QCOMPARE(r.url, QUrl(QStringLiteral("https://api.pcloud.com/logout")));
    QCOMPARE(r.method, QByteArray("GET"));
    pc.insert(QStringLiteral("hostname"), QStringLiteral("eapi.pcloud.com"));
    QVERIFY(buildRequest(QStringLiteral("pcloud"), pc, QString(), &r));
    QCOMPARE(r.url.host(), QStringLiteral("eapi.pcloud.com"));
    pc.insert(QStringLiteral("hostname"), QStringLiteral("evil.example"));
    QString why;
    QVERIFY(!buildRequest(QStringLiteral("pcloud"), pc, QString(), &r, &why)); // never send a token to a foreign host
    QVERIFY(!why.isEmpty());

    QVERIFY(!buildRequest(QStringLiteral("onedrive"), gd, QString(), &r));
    QVERIFY(!buildRequest(QStringLiteral("drive"), QJsonObject(), QString(), &r));

    QVERIFY(responseConfirmsRevocation(QStringLiteral("drive"), 200, QByteArray()));
    QVERIFY(!responseConfirmsRevocation(QStringLiteral("drive"), 400, QByteArray()));
    QVERIFY(responseConfirmsRevocation(QStringLiteral("pcloud"), 200, "{\"result\":0,\"auth_deleted\":true}"));
    QVERIFY(!responseConfirmsRevocation(QStringLiteral("pcloud"), 200, "{\"result\":2000,\"error\":\"Log in failed.\"}"));

    QCOMPARE(manageUrl(QStringLiteral("onedrive"), QJsonObject()), QUrl(QStringLiteral("https://account.live.com/consent/Manage")));
    QJsonObject biz;
    biz.insert(QStringLiteral("drive_type"), QStringLiteral("business"));
    QCOMPARE(manageUrl(QStringLiteral("onedrive"), biz), QUrl(QStringLiteral("https://myapps.microsoft.com")));
    QJsonObject nc;
    nc.insert(QStringLiteral("vendor"), QStringLiteral("nextcloud"));
    nc.insert(QStringLiteral("url"), QStringLiteral("https://cloud.example.com/remote.php/dav/files/anna"));
    QCOMPARE(manageUrl(QStringLiteral("webdav"), nc), QUrl(QStringLiteral("https://cloud.example.com/index.php/settings/user/security")));
}

void PaneroCloudTest::identityRequests()
{
    using namespace PaneroCloudRevoke;
    QJsonObject cfg;
    cfg.insert(QStringLiteral("token"), QStringLiteral("{\"access_token\":\"AT\"}"));
    Request r;
    QVERIFY(buildIdentityRequest(QStringLiteral("onedrive"), cfg, &r));
    QCOMPARE(r.url.host(), QStringLiteral("graph.microsoft.com"));
    QCOMPARE(r.url.scheme(), QStringLiteral("https"));
    QVERIFY(buildIdentityRequest(QStringLiteral("drive"), cfg, &r));
    QCOMPARE(r.url.host(), QStringLiteral("www.googleapis.com"));
    QVERIFY(buildIdentityRequest(QStringLiteral("dropbox"), cfg, &r));
    QCOMPARE(r.body, QByteArray("null"));
    cfg.insert(QStringLiteral("hostname"), QStringLiteral("evil.example"));
    QVERIFY(!buildIdentityRequest(QStringLiteral("pcloud"), cfg, &r));
    QVERIFY(!buildIdentityRequest(QStringLiteral("webdav"), cfg, &r));
    QVERIFY(!buildIdentityRequest(QStringLiteral("drive"), QJsonObject(), &r));
    QCOMPARE(parseIdentity(QStringLiteral("onedrive"), R"({"owner":{"user":{"displayName":"Test User","email":"t@example.com"}}})"),
             QStringLiteral("Test User <t@example.com>"));
    QCOMPARE(parseIdentity(QStringLiteral("onedrive"), R"({"owner":{"user":{"displayName":"Test User","id":"abc"}}})"),
             QStringLiteral("Test User (ID abc)"));
    QCOMPARE(parseIdentity(QStringLiteral("drive"), R"({"user":{"displayName":"A B","emailAddress":"a@gmail.com"}})"),
             QStringLiteral("A B <a@gmail.com>"));
    QCOMPARE(parseIdentity(QStringLiteral("dropbox"), R"({"name":{"display_name":"D"},"email":"d@x.org"})"), QStringLiteral("D <d@x.org>"));
    QCOMPARE(parseIdentity(QStringLiteral("pcloud"), R"({"result":0,"email":"p@x.org"})"), QStringLiteral("p@x.org"));
    QVERIFY(parseIdentity(QStringLiteral("pcloud"), R"({"result":2000})").isEmpty());
    QVERIFY(parseIdentity(QStringLiteral("box"), "not json").isEmpty());
}

void PaneroCloudTest::oneDriveMainDrive()
{
    QString id, type;
    QVERIFY(PaneroCloudRevoke::parseMainDrive(R"({"id":"b!AbC-12_x.y","driveType":"personal"})", &id, &type));
    QCOMPARE(id, QStringLiteral("b!AbC-12_x.y"));
    QCOMPARE(type, QStringLiteral("personal"));
    QVERIFY(!PaneroCloudRevoke::parseMainDrive(R"({"id":"x y","driveType":"personal"})", &id, &type));
    QVERIFY(!PaneroCloudRevoke::parseMainDrive(R"({"id":"abc","driveType":"a=b c"})", &id, &type));
    QVERIFY(!PaneroCloudRevoke::parseMainDrive("{}", &id, &type));
    // verbatim shape of rclone 1.76 stdout while OneDrive's drive listing fails
    PaneroCloudSetup::SetupOutputWatcher w;
    QVERIFY(!w.feed("Failed to query available drives: /me/drives: HTTP error 401 (401 Unauthorized) returned body: "
                    "\"{\\\"error\\\":{\\\"code\\\":\\\"InvalidAuthenticationToken\\\"}}\"\nEnter the drive ID "));
    QVERIFY(!w.stuck());
    QVERIFY(!w.feed("manually instead\n\nFailed to query available drives: RootURL not"));
    QVERIFY(w.feed(" set\n"));
    QVERIFY(w.error().startsWith(QLatin1String("Failed to query available drives: /me/drives: HTTP error 401")));
    PaneroCloudSetup::SetupOutputWatcher ok;
    QVERIFY(!ok.feed("[od]\ntype = onedrive\ntoken = {\"access_token\":\"SECRET\"}\ndrive_type = personal\n"));
    QVERIFY(ok.error().isEmpty());
}

void PaneroCloudTest::slowPaths()
{
    // XDG_RUNTIME_DIR is <tmp>/run (initTestCase)
    const QString run = m_tmp.path() + QStringLiteral("/run");
    QVERIFY(PaneroSlowPaths::isSlowPath(run + QStringLiteral("/panero-cloud/OneDrive/Docs/a.txt")));
    QVERIFY(PaneroSlowPaths::isSlowPath(run + QStringLiteral("/gvfs/smb-share:server=x/f")));
    QVERIFY(!PaneroSlowPaths::isSlowPath(m_tmp.path() + QStringLiteral("/home/Cloud Offline/OneDrive/a.txt")));
    QVERIFY(!PaneroSlowPaths::isSlowPath(QStringLiteral("/usr/share")));
    QVERIFY(!PaneroSlowPaths::isSlowPath(run + QStringLiteral("/panero-cloudX/a")));
    QCOMPARE(PaneroSlowPaths::mountRoot(run + QStringLiteral("/panero-cloud/OneDrive/Docs/a.txt")), run + QStringLiteral("/panero-cloud/OneDrive"));
    QCOMPARE(PaneroSlowPaths::mountRoot(run + QStringLiteral("/panero-cloud/OneDrive")), run + QStringLiteral("/panero-cloud/OneDrive"));
    QVERIFY(PaneroSlowPaths::mountRoot(QStringLiteral("/home/x")).isEmpty());
    QVERIFY(PaneroSlowPaths::isCloudRoot(run + QStringLiteral("/panero-cloud/OneDrive")));
    QVERIFY(PaneroSlowPaths::isCloudRoot(run + QStringLiteral("/panero-cloud/OneDrive/")));
    QVERIFY(!PaneroSlowPaths::isCloudRoot(run + QStringLiteral("/panero-cloud/OneDrive/Docs")));
    QVERIFY(!PaneroSlowPaths::isCloudRoot(run + QStringLiteral("/panero-cloud")));
    QVERIFY(!PaneroSlowPaths::isCloudRoot(run + QStringLiteral("/gvfs/smb-share:server=x")));
    QVERIFY(!PaneroSlowPaths::isCloudRoot(QStringLiteral("/")));
    // listing by extension only never needs the file
    const QMimeDatabase db;
    QCOMPARE(db.mimeTypeForFile(QStringLiteral("/nonexistent/x.xlsx"), QMimeDatabase::MatchExtension).name(),
             QStringLiteral("application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"));
}

void PaneroCloudTest::cacheMeta()
{
    QCOMPARE(vfsMetaFile(QStringLiteral("/c/gd"), QStringLiteral("gd"), QStringLiteral("Docs/a.txt")), QStringLiteral("/c/gd/vfsMeta/gd/Docs/a.txt"));
    QVERIFY(vfsMetaFile(QStringLiteral("/c/gd"), QStringLiteral("gd"), QStringLiteral("../x")).isEmpty());
    const QString meta = m_tmp.path() + QStringLiteral("/meta.json");
    QFile f(meta);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("{\"Size\": 3, \"Dirty\": true}");
    f.close();
    QVERIFY(isDirtyMeta(meta));
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write("{\"Size\": 3, \"Dirty\": false}");
    f.close();
    QVERIFY(!isDirtyMeta(meta));
    QVERIFY(!isDirtyMeta(m_tmp.path() + QStringLiteral("/missing.json")));
}

void PaneroCloudTest::rcProtocol()
{
    PaneroRc::Credentials c = PaneroRc::newCredentials(QStringLiteral("/x/s.sock"));
    QVERIFY(c.isValid());
    QCOMPARE(c.user.size(), 32);
    QVERIFY(c.password != PaneroRc::newCredentials(QStringLiteral("/x/s.sock")).password);
    const QByteArray req = PaneroRc::buildRequest(c, QStringLiteral("vfs/refresh"), QJsonObject{{QStringLiteral("dir"), QStringLiteral("a b/c")}});
    QVERIFY(req.startsWith("POST /vfs/refresh HTTP/1.1\r\n"));
    QVERIFY(req.contains("Authorization: Basic " + (c.user + ':' + c.password).toBase64() + "\r\n"));
    QVERIFY(req.endsWith("\r\n\r\n{\"dir\":\"a b/c\"}"));
    // header injection through the method name is not possible
    QVERIFY(!PaneroRc::buildRequest(c, QStringLiteral("x\r\nEvil: 1"), QJsonObject()).contains("\r\nEvil"));

    int status = 0;
    QJsonObject body;
    QVERIFY(PaneroRc::parseResponse("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 16\r\n\r\n{\"jobid\": 7}\n", &status, &body));
    QCOMPARE(status, 200);
    QCOMPARE(body.value(QStringLiteral("jobid")).toInt(), 7);
    QVERIFY(PaneroRc::parseResponse("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\n{\"a\":\r\n2\r\n1}\r\n0\r\n\r\n", &status, &body));
    QCOMPARE(body.value(QStringLiteral("a")).toInt(), 1);
    QVERIFY(PaneroRc::parseResponse("HTTP/1.1 401 Unauthorized\r\n\r\n401 Unauthorized\n", &status, &body));
    QCOMPARE(status, 401);
    QVERIFY(!PaneroRc::parseResponse("garbage", &status, &body));
    QVERIFY(!PaneroRc::parseResponse("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n", &status, &body));
}

void PaneroCloudTest::folderCache()
{
    const QString mnt = m_tmp.path() + QStringLiteral("/fc/mnt");
    const QString cache = m_tmp.path() + QStringLiteral("/fc/cache");
    QDir().mkpath(mnt + QStringLiteral("/sub/deeper"));
    QDir().mkpath(mnt + QStringLiteral("/emptydir"));
    auto write = [](const QString &path, const QByteArray &data) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data);
    };
    write(mnt + QStringLiteral("/a.txt"), "hello");
    write(mnt + QStringLiteral("/sub/deeper/b.txt"), "world!");
    write(mnt + QStringLiteral("/sub/zero.gdoc"), QByteArray()); // e.g. a Google Doc: nothing to download
    // nothing in the cache yet
    QCOMPARE(int(folderCacheState(mnt, cache)), int(FolderCache::Incomplete));
    write(cache + QStringLiteral("/a.txt"), "hello");
    QCOMPARE(int(folderCacheState(mnt, cache)), int(FolderCache::Incomplete));
    QCOMPARE(int(folderCacheState(mnt + QStringLiteral("/emptydir"), cache + QStringLiteral("/emptydir"))), int(FolderCache::Incomplete));
    write(cache + QStringLiteral("/sub/deeper/b.txt"), "world");
    QCOMPARE(int(folderCacheState(mnt, cache)), int(FolderCache::Incomplete)); // shorter than the file
    write(cache + QStringLiteral("/sub/deeper/b.txt"), "world!");
    QCOMPARE(int(folderCacheState(mnt, cache)), int(FolderCache::Complete));
    QCOMPARE(int(folderCacheState(mnt + QStringLiteral("/sub"), cache + QStringLiteral("/sub"))), int(FolderCache::Complete));
    QCOMPARE(int(folderCacheState(mnt, cache, 3)), int(FolderCache::TooLarge));
    // a sparse (partly downloaded) cache file is not complete
    QFile sparse(cache + QStringLiteral("/a.txt"));
    QVERIFY(sparse.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(sparse.resize(5));
    sparse.close();
    QCOMPARE(int(folderCacheState(mnt, cache)), int(FolderCache::Incomplete));
}

void PaneroCloudTest::callbackPort()
{
    QString why;
    QTcpServer squatter;
    if (!squatter.listen(QHostAddress::LocalHost, PaneroCloudSetup::CALLBACK_PORT))
        QSKIP("port 53682 is in use on this machine");
    QVERIFY(!PaneroCloudSetup::callbackPortFree(&why));
    QVERIFY(why.contains(QLatin1String("53682")));
    squatter.close();
    QTcpServer squatter6;
    if (squatter6.listen(QHostAddress::LocalHostIPv6, PaneroCloudSetup::CALLBACK_PORT)) {
        QVERIFY(!PaneroCloudSetup::callbackPortFree(&why));
        squatter6.close();
    }
    QVERIFY2(PaneroCloudSetup::callbackPortFree(&why), qPrintable(why));
}

// A drive in Panero's own rclone configuration (not encrypted: no keyring in this test).
PaneroCloud::Entry PaneroCloudTest::drive(const QString &name, const QString &type, const QByteArray &option)
{
    QDir().mkpath(QFileInfo(PaneroRclone::configPath()).path());
    QFile file(PaneroRclone::configPath());
    if (file.open(QIODevice::WriteOnly))
        file.write("[" + name.toUtf8() + "]\ntype = " + type.toUtf8() + "\n" + option + "\n");
    PaneroCloud::Entry entry;
    entry.id = QStringLiteral("rclone:") + name;
    entry.type = QStringLiteral("rclone");
    entry.rcloneRemote = name;
    entry.rcloneType = type;
    return entry;
}

void PaneroCloudTest::bisyncCompare()
{
    using namespace PaneroBisync;
    // `rclone backend features` of: a folder, "Other WebDAV server", OwnCloud, no answer
    QCOMPARE(int(compareFromFeatures("{\"Name\":\"local\",\"Precision\":1,\"Hashes\":[\"md5\"]}")), int(Compare::Times));
    QCOMPARE(int(compareFromFeatures("{\"Name\":\"other\",\"Precision\":3153600000000000000,\"Hashes\":[]}")), int(Compare::Nothing));
    QCOMPARE(int(compareFromFeatures("{\"Name\":\"oc\",\"Precision\":3153600000000000000,\"Hashes\":[\"sha1\"]}")), int(Compare::Checksums));
    QCOMPARE(int(compareFromFeatures("{\"Name\":\"drive\",\"Precision\":1000000,\"Hashes\":[]}")), int(Compare::Times));
    QCOMPARE(int(compareFromFeatures("")), int(Compare::Unknown));
}

void PaneroCloudTest::bisyncAnswers_data()
{
    using PaneroBisync::Outcome;
    QTest::addColumn<int>("exitCode");
    QTest::addColumn<QString>("log");
    QTest::addColumn<int>("outcome");
    QTest::addColumn<bool>("inCloud");
    QTest::addColumn<int>("deleted");
    QTest::addColumn<int>("conflicts");
    // rclone 1.76's own words
    QTest::newRow("done") << 0 << "" << int(Outcome::Done) << false << 0 << 0;
    QTest::newRow("conflict") << 0
                              << "2026/12/24 06:38:55 NOTICE: - Path1             Renaming Path1 copy                         - W/cloud/Docs/f1.conflict1.txt\n"
                              << int(Outcome::Done) << false << 0 << 1;
    QTest::newRow("many here") << 1
                               << "2026/12/24 06:38:55 ERROR : Safety abort: too many deletes (>50%, 4 of 6) on Path2 \"W/m/Docs/\". Run with --force if desired.\n"
                                  "2026/12/24 06:38:55 NOTICE: Failed to bisync: too many deletes\n"
                               << int(Outcome::ManyDeleted) << false << 4 << 0;
    QTest::newRow("many in the cloud") << 1
                                       << "2026/12/24 06:38:55 ERROR : Safety abort: too many deletes (>50%, 5 of 6) on Path1 \"W/cloud/Docs/\". Run with --force if desired.\n"
                                       << int(Outcome::ManyDeleted) << true << 5 << 0;
    QTest::newRow("all here") << 7
                              << "2026/12/24 06:38:55 ERROR : Empty current Path2 listing. Cannot sync to an empty directory: W/wd/x\n"
                                 "2026/12/24 06:38:55 ERROR : Bisync aborted. Must run --resync to recover.\n"
                              << int(Outcome::ManyDeleted) << false << 0 << 0;
    QTest::newRow("all in the cloud") << 7 << "2026/12/24 06:38:55 ERROR : Empty current Path1 listing. Cannot sync to an empty directory: W/wd/x\n"
                                      << int(Outcome::ManyDeleted) << true << 0 << 0;
    QTest::newRow("was empty") << 7 << "2026/12/24 06:38:55 ERROR : Empty prior Path1 listing. Cannot sync to an empty directory: W/wd/x\n"
                               << int(Outcome::WasEmpty) << true << 0 << 0;
    QTest::newRow("renamed in the cloud") << 7
                                          << "2026/12/24 06:38:55 ERROR : march: error during march: directory not found\n"
                                             "2026/12/24 06:38:55 ERROR : Bisync critical error: directory not found\n"
                                             "2026/12/24 06:38:55 ERROR : Bisync aborted. Error is retryable without --resync due to --resilient mode.\n"
                                          << int(Outcome::CloudFolderMissing) << false << 0 << 0;
    // review 2-8: a lost connection asked for a repair
    QTest::newRow("connection lost") << 7
                                     << "2026/12/24 06:39:01 ERROR : Bisync critical error: Propfind \"http://127.0.0.1:1/Docs/\": dial tcp 127.0.0.1:1: connect: connection refused\n"
                                        "2026/12/24 06:39:01 ERROR : Bisync aborted. Error is retryable without --resync due to --resilient mode.\n"
                                     << int(Outcome::TryAgain) << false << 0 << 0;
    QTest::newRow("lists lost") << 7
                                << "2026/12/24 06:38:57 ERROR : Bisync critical error: cannot find prior Path1 or Path2 listings, likely due to critical error on prior run \n"
                                   "2026/12/24 06:38:57 ERROR : Bisync aborted. Error is retryable without --resync due to --resilient mode.\n"
                                << int(Outcome::NeedsRepair) << false << 0 << 0;
    QTest::newRow("must resync") << 7 << "2026/12/24 06:38:57 ERROR : Bisync aborted. Must run --resync to recover.\n"
                                 << int(Outcome::NeedsRepair) << false << 0 << 0;
}

void PaneroCloudTest::bisyncAnswers()
{
    QFETCH(int, exitCode);
    QFETCH(QString, log);
    QFETCH(int, outcome);
    QFETCH(bool, inCloud);
    QFETCH(int, deleted);
    QFETCH(int, conflicts);
    const PaneroBisync::Result r = PaneroBisync::parse(exitCode, log);
    QCOMPARE(int(r.outcome), outcome);
    if (r.outcome == PaneroBisync::Outcome::ManyDeleted)
        QCOMPARE(r.inCloud, inCloud);
    QCOMPARE(r.deleted, deleted);
    QCOMPARE(r.conflicts, conflicts);
    // rclone's advice for its command line is none for the user (2-7, 2-12)
    for (const char *advice : {"--force", "--resync", "deletefile", "dial tcp"})
        QVERIFY2(!r.error.contains(QLatin1String(advice)), qPrintable(r.error));
    QCOMPARE(r.noConnection, qstrcmp(QTest::currentDataTag(), "connection lost") == 0);
}

void PaneroCloudTest::bisyncArguments()
{
    using namespace PaneroBisync;
    Run run;
    run.remote = QStringLiteral("gd");
    run.pin = QStringLiteral("Docs");
    run.mirror = QStringLiteral("/m/Docs");
    run.workdir = QStringLiteral("/w");
    run.backup = QStringLiteral("/b");
    run.cloudBackup = QStringLiteral(".panero-backup/now/Docs");
    QStringList args = arguments(run);
    QCOMPARE(args.mid(0, 3), (QStringList{QStringLiteral("bisync"), QStringLiteral("gd:Docs"), QStringLiteral("/m/Docs")}));
    QVERIFY(args.contains(QStringLiteral("--suffix-keep-extension"))); // 2-14: report.conflict1.docx
    for (const char *never : {"--resync", "--force", "--backup-dir1", "--backup-dir2", "--compare"})
        QVERIFY2(!args.contains(QLatin1String(never)), never);
    run.resync = run.repair = true;
    args = arguments(run);
    QCOMPARE(args.at(args.indexOf(QStringLiteral("--backup-dir1")) + 1), QStringLiteral("gd:.panero-backup/now/Docs")); // 2-8
    QCOMPARE(args.at(args.indexOf(QStringLiteral("--backup-dir2")) + 1), QStringLiteral("/b"));
    // the whole drive: its backups and Panero's own mark are not synchronised
    run.pin.clear();
    args = arguments(run);
    QCOMPARE(args.at(1), QStringLiteral("gd:"));
    QVERIFY(args.contains(QStringLiteral("/.panero-backup/**")));
    QVERIFY(args.contains(QStringLiteral("/.panero-cloud-id")));

    QVERIFY(isPartFile(QStringLiteral("photo1.jpg.28470625.partial")));
    QVERIFY(!isPartFile(QStringLiteral("my.partial")));
    const QString log = QStringLiteral("2026/12/24 06:38:55 INFO  : sub/photo 1.jpg: Copied (new)\n2026/12/24 06:38:55 INFO  : big.bin: Multi-thread Copied (new)\n"
                                       "2026/12/24 06:38:55 INFO  : There was nothing to transfer\n");
    QCOMPARE(copiedNames(log), (QStringList{QStringLiteral("sub/photo 1.jpg"), QStringLiteral("big.bin")}));
}

// names as Go quotes them, and a drive without times
void PaneroCloudTest::bisyncLists()
{
    const auto files = PaneroBisync::readList("# bisync listing v1 from 2026-12-25T09:04:01.473708554+0000\n"
                                              "-        6 - - 2026-12-25T09:04:00.387820173+0000 \"a.txt\"\n"
                                              "d       -1 - - 2026-12-25T09:04:00.388820181+0000 \"empty\"\n"
                                              "-        4 md5:0123 - - \"sub/b \\\"q\\\" \\\\ \303\274\\t\\u00a0.txt\"\n");
    QCOMPARE(files.count(), 2);
    QCOMPARE(files.value(QStringLiteral("a.txt")).time, QDateTime(QDate(2026, 12, 25), QTime(9, 4, 0, 387), Qt::UTC).toMSecsSinceEpoch());
    const auto b = files.constFind(QString::fromUtf8("sub/b \"q\" \\ \303\274\t\302\240.txt"));
    QVERIFY(b != files.constEnd());
    QCOMPARE(b->size, qint64(4));
    QCOMPARE(b->time, qint64(-1));
}

// review 2-5 and the second review: only what the cloud is known to have is deleted, the rest goes to the Trash
void PaneroCloudTest::releasedCopies()
{
    using namespace PaneroBisync;
    const auto put = [](const QString &path, const QByteArray &text) {
        QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        return f.open(QIODevice::WriteOnly) && f.write(text) == text.size();
    };
    const QString trash = m_tmp.path() + QStringLiteral("/data/Trash/files");
    Mirror m;
    m.path = m_tmp.path() + QStringLiteral("/home/kept/Docs");
    for (const char *name : {"/old.txt", "/sub/old.txt", "/a.bin.0123abcd.partial"})
        QVERIFY(put(m.path + QLatin1String(name), "in the cloud"));
    QTest::qWait(30);
    m.goodRun = QDateTime::currentMSecsSinceEpoch();
    // bisync's lists of that run, as rclone 1.76 writes them
    m.lists = m_tmp.path() + QStringLiteral("/lists");
    const auto line = [&m](const char *name) {
        const QDateTime time = QFileInfo(m.path + QLatin1Char('/') + QLatin1String(name)).lastModified().toUTC();
        return QStringLiteral("-       12 - - %1 \"%2\"\n").arg(time.toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzz")) + QLatin1String("123456+0000"), QLatin1String(name)).toUtf8();
    };
    const QByteArray list = "# bisync listing v1 from 2026-12-25T09:04:01.473708554+0000\n" + line("old.txt")
        + "d       -1 - - 2026-12-25T09:04:00.387820173+0000 \"sub\"\n" + line("sub/old.txt");
    QVERIFY(put(m.lists + QStringLiteral("/gd_Docs..home_kept_Docs.path1.lst"), list));
    QVERIFY(put(m.lists + QStringLiteral("/gd_Docs..home_kept_Docs.path2.lst"), list));
    QVERIFY(!changes(m).changed);
    QCOMPARE(changes(m).unlisted, QStringList());
    // a folder that is moved in brings old files: only the lists show that the cloud has none of them
    QVERIFY(put(m_tmp.path() + QStringLiteral("/home/Trip/holiday.jpg"), "only here too"));
    m.goodRun = QDateTime::currentMSecsSinceEpoch() + 40;
    QTest::qWait(60);
    QVERIFY(QDir().rename(m_tmp.path() + QStringLiteral("/home/Trip"), m.path + QStringLiteral("/Trip")));
    QVERIFY(!changes(m).changed);
    QCOMPARE(changes(m).unlisted, QStringList{m.path + QStringLiteral("/Trip/holiday.jpg")});
    QTest::qWait(30);
    QVERIFY(put(m.path + QStringLiteral("/sub/new.txt"), "only here"));
    QVERIFY(QFile::link(QStringLiteral("old.txt"), m.path + QStringLiteral("/link")));
    QVERIFY(changes(m).changed);
    Released r = release(m);
    QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
    QCOMPARE(r.deleted, 3);
    QCOMPARE(r.toTrash, 3);
    QVERIFY(!QFileInfo::exists(m.path));
    QVERIFY(QFileInfo::exists(trash + QStringLiteral("/Docs/Trip/holiday.jpg")));
    QVERIFY(QFileInfo::exists(trash + QStringLiteral("/Docs/sub/new.txt")));
    QVERIFY(QFileInfo(trash + QStringLiteral("/Docs/link")).isSymLink());
    QVERIFY(!QFileInfo::exists(trash + QStringLiteral("/Docs/old.txt")));

    // a first download that was stopped: its log says what came from the cloud
    m.path = m_tmp.path() + QStringLiteral("/home/kept/Photos");
    m.goodRun = 0;
    m.firstLog = m_tmp.path() + QStringLiteral("/first.log");
    QVERIFY(put(m.firstLog, "2026/12/24 06:38:55 INFO  : one.jpg: Copied (new)\n2026/12/24 06:38:55 INFO  : two.jpg: Copied (new)\n"));
    m.firstRun = QDateTime::currentMSecsSinceEpoch();
    for (const char *name : {"/one.jpg", "/two.jpg", "/mine.jpg"})
        QVERIFY(put(m.path + QLatin1String(name), "photo"));
    QFile one(m.path + QStringLiteral("/one.jpg")); // rclone gives a file the time it has in the cloud
    QVERIFY(one.open(QIODevice::ReadWrite) && one.setFileTime(QDateTime::currentDateTime().addDays(-3), QFileDevice::FileModificationTime));
    one.close();
    r = release(m);
    QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
    QCOMPARE(r.deleted, 1); // two.jpg was changed after it came
    QCOMPARE(r.toTrash, 2);
    QVERIFY(QFileInfo::exists(trash + QStringLiteral("/Photos/mine.jpg")));
    QVERIFY(QFileInfo::exists(trash + QStringLiteral("/Photos/two.jpg")));
}

// review 2-6: a cache file that rclone holds open for some program must stay
void PaneroCloudTest::filesOpenThroughRclone()
{
    const QString cache = m_tmp.path() + QStringLiteral("/cache/open");
    QDir().mkpath(cache + QStringLiteral("/vfs/gd"));
    for (const char *name : {"/vfs/gd/open.db", "/vfs/gd/closed.db"}) {
        QFile f(cache + QLatin1String(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
    }
    QCOMPARE(openFiles(cache, "rclone"), QSet<QString>());
    // stands in for rclone: a process with that name that has the file open
    const QString program = m_tmp.path() + QStringLiteral("/panero-rclone");
    QVERIFY(QFile::copy(QStandardPaths::findExecutable(QStringLiteral("sleep")), program));
    QProcess rclone;
    rclone.setStandardInputFile(cache + QStringLiteral("/vfs/gd/open.db"));
    rclone.start(program, {QStringLiteral("30")});
    QVERIFY(rclone.waitForStarted());
    QTRY_COMPARE(openFiles(cache, "rclone"), QSet<QString>{QFileInfo(cache + QStringLiteral("/vfs/gd/open.db")).canonicalFilePath()});
    QCOMPARE(openFiles(cache).count(), 1);
    QCOMPARE(openFiles(cache, "another"), QSet<QString>());
    rclone.kill();
    rclone.waitForFinished();
}

// rclone writes a file's note anew in place: who looks just then finds it empty or half
// written, and that is not "uploaded" (the cache would be deleted with the only copy)
void PaneroCloudTest::notesThatAreBeingWritten()
{
    QTemporaryDir cache;
    const QString folder = cache.path() + QStringLiteral("/vfsMeta/gd");
    QVERIFY(QDir().mkpath(folder));
    const auto note = [&folder](const QString &name, const QByteArray &text) {
        QFile f(folder + QLatin1Char('/') + name);
        return f.open(QIODevice::WriteOnly) && f.write(text) == text.size();
    };
    QVERIFY(note(QStringLiteral("clean.txt"), "{\"Size\": 3, \"Dirty\": false}"));
    QCOMPARE(dirtyCacheEntries(cache.path()), 0);
    QVERIFY(note(QStringLiteral("film.mp4"), "{\"Size\": 3, \"Dirty\": true}"));
    QCOMPARE(dirtyCacheEntries(cache.path()), 1);

    std::atomic_bool end{false};
    std::thread rclone([&end, &folder]() {
        while (!end) {
            QFile f(folder + QStringLiteral("/film.mp4"));
            f.open(QIODevice::WriteOnly);
            QThread::msleep(3);
            f.write("{\"Size\": 3, ");
            f.flush();
            QThread::msleep(3);
            f.write("\"Dirty\": true}");
            f.close();
            QThread::msleep(4);
        }
    });
    int missed = 0;
    for (int i = 0; i < 60; ++i) {
        missed += dirtyCacheEntries(cache.path()) != 1;
        missed += !isDirtyMeta(folder + QStringLiteral("/film.mp4")); // Free Up Space deletes what is not
        QThread::msleep(1);
    }
    end = true;
    rclone.join();
    QCOMPARE(missed, 0);

    // a note that stays like that (a full disk, a crash): nobody knows, so it is not "uploaded"
    QVERIFY(note(QStringLiteral("film.mp4"), ""));
    QVERIFY(note(QStringLiteral("half.txt"), "{\"Size\": 3, "));
    QElapsedTimer time;
    time.start();
    QCOMPARE(dirtyCacheEntries(cache.path()), 2);
    QVERIFY(time.elapsed() < 2000);
}

// review 2-1: nothing can be put beside the drives, in a folder that is emptied at logout
void PaneroCloudTest::baseFolderIsReadOnly()
{
    if (::geteuid() == 0)
        QSKIP("root writes into every folder");
    const QString base = PaneroCloudUtils::mountBaseDir();
    QVERIFY(!PaneroCloudUtils::controlDir().isEmpty());
    QVERIFY(QFileInfo(base + QStringLiteral("/.control")).isWritable());
    QVERIFY(!QDir().mkpath(base + QStringLiteral("/TestDrive")));
    {
        const PaneroCloudUtils::OpenMountBase open;
        QVERIFY(open.ok());
        QVERIFY(QDir().mkpath(base + QStringLiteral("/TestDrive")));
    }
    QVERIFY(!QFile::rename(m_tmp.path() + QStringLiteral("/home"), base + QStringLiteral("/moved")));
    // files that an earlier version left there are found and said
    PaneroCloud::Entry e;
    e.id = QStringLiteral("rclone:TestDrive");
    e.type = QStringLiteral("rclone");
    e.rcloneRemote = QStringLiteral("TestDrive");
    QCOMPARE(PaneroCloud::filesLeftBehind(e), QString());
    QFile f(base + QStringLiteral("/TestDrive/one.jpg"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.close();
    QCOMPARE(PaneroCloud::filesLeftBehind(e), base + QStringLiteral("/TestDrive"));
    QVERIFY(f.remove());
    const PaneroCloudUtils::OpenMountBase open;
    QVERIFY(QDir().rmdir(base + QStringLiteral("/TestDrive")));
}

// A pCloud drive that is refused must not stay "Connecting…" (review 2-10)
void PaneroCloudTest::connectingNeverSticks()
{
    if (PaneroRclone::program().isEmpty() || !PaneroCloud::fuseAvailable())
        QSKIP("rclone or the FUSE tools are missing");
    const PaneroCloud::Entry entry = drive(QStringLiteral("pc"), QStringLiteral("pcloud"), "hostname = example.invalid");
    auto *cloud = PaneroCloud::instance();
    QSignalSpy failed(cloud, &PaneroCloud::mountFailed);
    for (int attempt = 1; attempt <= 2; ++attempt) {
        cloud->mount(entry);
        QCOMPARE(failed.count(), attempt);
        QVERIFY2(failed.last().at(1).toString().contains(QLatin1String("example.invalid")), qPrintable(failed.last().at(1).toString()));
        QVERIFY(!cloud->isMounting(entry.id));
    }
}

// Cancelled in the moment in which rclone is asked about the drive (review 2-10, a crash)
void PaneroCloudTest::cancelWhileRcloneIsAsked()
{
    if (PaneroRclone::program().isEmpty() || !PaneroCloud::fuseAvailable())
        QSKIP("rclone or the FUSE tools are missing");
    const PaneroCloud::Entry entry = drive(QStringLiteral("al"), QStringLiteral("alias"), "remote = " + QFile::encodeName(m_tmp.path()));
    // a long file, so that rclone needs a moment for its answer (it can be done in 30 ms)
    QFile config(PaneroRclone::configPath());
    QVERIFY(config.open(QIODevice::Append));
    config.write(QByteArray("# nothing\n").repeated(20000));
    config.close();
    auto *cloud = PaneroCloud::instance();
    QSignalSpy failed(cloud, &PaneroCloud::mountFailed);
    QSignalSpy mounted(cloud, &PaneroCloud::mounted);
    bool connecting = false;
    QTimer::singleShot(0, cloud, [&connecting, cloud, entry]() { // while mount() waits for rclone's answer
        connecting = cloud->isMounting(entry.id);
        cloud->mount(entry); // a second click changes nothing
        cloud->cancelMount(entry.id);
    });
    cloud->mount(entry);
    QVERIFY(connecting);
    QTRY_COMPARE(failed.count(), 1);
    QCOMPARE(failed.first().at(0).toString(), entry.id);
    QTest::qWait(500);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(mounted.count(), 0);
    QVERIFY(!cloud->isMounting(entry.id));
}

QTEST_GUILESS_MAIN(PaneroCloudTest)

#include "panerocloudtest.moc"

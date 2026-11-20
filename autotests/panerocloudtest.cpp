/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerocloud.h"
#include "panerocloudutils.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>

using namespace PaneroCloudUtils;

class PaneroCloudTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void buildServerUrl_data();
    void buildServerUrl();
    void serverPersistence();
    void cloudServerEntries();

private:
    QTemporaryDir m_tmp;
};

void PaneroCloudTest::initTestCase()
{
    // Keep KConfig and GIO out of the real desktop session.
    QVERIFY(m_tmp.isValid());
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(m_tmp.path()));
    qputenv("GIO_USE_VFS", "local");
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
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

void PaneroCloudTest::cloudServerEntries()
{
    PaneroCloud *cloud = PaneroCloud::instance();
    cloud->setConfig(KSharedConfig::openConfig(m_tmp.path() + QStringLiteral("/cloud-rc"), KConfig::SimpleConfig));
    QSignalSpy changed(cloud, &PaneroCloud::entriesChanged);
    const PaneroCloud::Entry e = cloud->addServer(QUrl(QStringLiteral("webdavs://dav.example.com/files")), QStringLiteral("Files"));
    QVERIFY(changed.count() >= 1);
    QVERIFY(e.isServer());
    QCOMPARE(e.label, QStringLiteral("Files"));
    QCOMPARE(e.url, QUrl(QStringLiteral("webdavs://dav.example.com/files")));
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

QTEST_GUILESS_MAIN(PaneroCloudTest)
#include "panerocloudtest.moc"

/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosystemcloud.h"

#include <QCoreApplication>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>
#include <KIO/Job>
#include <KIO/StatJob>
#include <KProtocolInfo>
#include <KProtocolManager>

class PaneroSystemCloudTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QCoreApplication::addLibraryPath(QStringLiteral(PANERO_TEST_PLUGIN_DIR));
    }

    void driveUrls()
    {
        const QUrl google = PaneroSystemCloud::driveUrl("google-drive://me@example.com/");
        QVERIFY(google.isValid());
        QCOMPARE(google.scheme(), QStringLiteral("panerocloud"));
        QVERIFY(!google.toString().contains(QStringLiteral("example.com")));
        const QUrl microsoft = PaneroSystemCloud::driveUrl("onedrive://account-id/");
        QVERIFY(microsoft.isValid());
        QVERIFY(google != microsoft);

        QVERIFY(!PaneroSystemCloud::driveUrl("file:///tmp/").isValid());
        QVERIFY(!PaneroSystemCloud::driveUrl("smb://nas/share").isValid());
        QVERIFY(!PaneroSystemCloud::driveUrl("google-drive://me:secret@example.com/").isValid());
        QVERIFY(!PaneroSystemCloud::driveUrl("onedrive://account-id/?token=value").isValid());
    }

    void childPaths()
    {
        const QUrl root = PaneroSystemCloud::driveUrl("onedrive://account-id/");
        const QString name = QStringLiteral("Résumé #%? & 100%.txt");
        const QUrl child = PaneroSystemCloud::childUrl(root, name);
        QStringList parts;
        QVERIFY(PaneroSystemCloud::pathParts(QUrl::fromEncoded(child.toEncoded()), parts));
        QCOMPARE(parts, QStringList({root.fileName(), name}));

        QVERIFY(!PaneroSystemCloud::childUrl(root, QStringLiteral("../other")).isValid());
        QVERIFY(!PaneroSystemCloud::pathParts(QUrl(QStringLiteral("panerocloud:/id/../another")), parts));
        QVERIFY(!PaneroSystemCloud::pathParts(QUrl(QStringLiteral("panerocloud:/id/encoded%2Fslash")), parts));
        QVERIFY(!PaneroSystemCloud::pathParts(QUrl(QStringLiteral("panerocloud://host/id")), parts));
        QVERIFY(!PaneroSystemCloud::pathParts(QUrl(QStringLiteral("panerocloud:/id?token=value")), parts));
    }

    void protocolIsReadOnly()
    {
        const QUrl url(QStringLiteral("panerocloud:/"));
        QVERIFY(KProtocolInfo::isKnownProtocol(url));
        QCOMPARE(KProtocolManager::fileNameUsedForCopying(url), KProtocolInfo::Name);
        QVERIFY(KProtocolManager::supportsListing(url));
        QVERIFY(KProtocolManager::supportsReading(url));
        QVERIFY(!KProtocolManager::supportsWriting(url));
        QVERIFY(!KProtocolManager::supportsMoving(url));
        QVERIFY(!KProtocolManager::supportsDeleting(url));
        QVERIFY(!KProtocolManager::supportsMakeDir(url));
    }

    void workerInEmptySession()
    {
        // A fresh bus and the native local monitor prevent the worker from
        // seeing real online accounts. Both successful and failing jobs go
        // through the same installed-style worker used by the panels.
        QTemporaryDir temp(QStringLiteral("/tmp/panero-cloud-test-XXXXXX"));
        QVERIFY(temp.isValid());
        auto env = QProcessEnvironment::systemEnvironment();
        for (const auto &key : {"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_RUNTIME_DIR"})
            env.insert(QLatin1String(key), temp.path());
        env.insert(QStringLiteral("GVFS_DISABLE_FUSE"), QStringLiteral("1"));
        env.insert(QStringLiteral("GIO_USE_VFS"), QStringLiteral("local"));
        env.insert(QStringLiteral("GIO_USE_VOLUME_MONITOR"), QStringLiteral("unix"));
        env.insert(QStringLiteral("QT_PLUGIN_PATH"), QStringLiteral(PANERO_TEST_PLUGIN_DIR));
        env.insert(QStringLiteral("PANERO_EMPTY_CLOUD_SESSION"), QStringLiteral("1"));

        QProcess test;
        test.setProcessEnvironment(env);
        test.setProcessChannelMode(QProcess::MergedChannels);
        test.start(QStringLiteral("dbus-run-session"),
                   {QStringLiteral("--"), QCoreApplication::applicationFilePath(), QStringLiteral("exerciseWorker")});
        QVERIFY(test.waitForFinished(20000));
        QVERIFY2(test.exitStatus() == QProcess::NormalExit && test.exitCode() == 0, test.readAll().constData());
    }

    void exerciseWorker()
    {
        if (!qEnvironmentVariableIsSet("PANERO_EMPTY_CLOUD_SESSION"))
            QSKIP("Run by workerInEmptySession");

        const QUrl root(QStringLiteral("panerocloud:/"));
        const QUrl child(QStringLiteral("panerocloud:/unmounted"));
        auto *statRoot = KIO::statDetails(root, KIO::StatJob::SourceSide, KIO::StatBasic, KIO::HideProgressInfo);
        QVERIFY(statRoot->exec());
        QVERIFY(statRoot->statResult().stringValue(KIO::UDSEntry::UDS_LOCAL_PATH).isEmpty());
        auto *list = KIO::listDir(root, KIO::HideProgressInfo);
        QVERIFY(list->exec());
        auto *statChild = KIO::statDetails(child, KIO::StatJob::SourceSide, KIO::StatBasic, KIO::HideProgressInfo);
        QVERIFY(!statChild->exec());
        QCOMPARE(statChild->error(), int(KIO::ERR_DOES_NOT_EXIST));
        auto *mkdirJob = KIO::mkdir(child);
        QVERIFY(!mkdirJob->exec());
        QCOMPARE(mkdirJob->error(), int(KIO::ERR_UNSUPPORTED_ACTION));
        auto *deleteJob = KIO::file_delete(child, KIO::HideProgressInfo);
        QVERIFY(!deleteJob->exec());
        QCOMPARE(deleteJob->error(), int(KIO::ERR_UNSUPPORTED_ACTION));
        auto *uploadJob = KIO::storedPut(QByteArray("test"), child, -1, KIO::HideProgressInfo);
        QVERIFY(!uploadJob->exec());
        QCOMPARE(uploadJob->error(), int(KIO::ERR_UNSUPPORTED_ACTION));
    }
};

QTEST_GUILESS_MAIN(PaneroSystemCloudTest)
#include "panerosystemcloudtest.moc"

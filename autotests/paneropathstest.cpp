/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropaths.h"

#include <QDir>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QTest>

class PaneroPathsTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
#ifdef Q_OS_WIN
        // Windows takes Home from the user token (HOME is ignored); only path logic is tested
        m_homePath = QDir::homePath();
#else
        QVERIFY(m_home.isValid());
        QDir(m_home.path()).mkpath(QStringLiteral("Documents/Invoices/2026"));
        qputenv("HOME", QFile::encodeName(m_home.path()));
        m_homePath = m_home.path();
#endif
    }

    void insideHomeIsHome()
    {
        // also inside folders the places list knows (Documents): upstream rooted there
        const QUrl home = QUrl::fromLocalFile(QDir::cleanPath(m_homePath));
        QCOMPARE(PaneroPaths::homeOrDriveRoot(home), home);
        QCOMPARE(PaneroPaths::homeOrDriveRoot(QUrl::fromLocalFile(m_homePath + QStringLiteral("/Documents"))), home);
        QCOMPARE(PaneroPaths::homeOrDriveRoot(QUrl::fromLocalFile(m_homePath + QStringLiteral("/Documents/Invoices/2026/"))), home);
    }

    void displayHasNoInternalAddress()
    {
        QCOMPARE(PaneroPaths::display(QUrl::fromLocalFile(m_homePath)), QStringLiteral("~"));
        QCOMPARE(PaneroPaths::display(QUrl::fromLocalFile(m_homePath + QStringLiteral("/Documents/"))), QStringLiteral("~/Documents"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("file:///srv/a%20b"))), QStringLiteral("/srv/a b"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("trash:/"))), QStringLiteral("Trash"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("trash:/0-Old/2024"))), QStringLiteral("Trash/Old/2024"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("virt:/"))), QStringLiteral("Lists"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("virt:/Search Results"))), QStringLiteral("Search Results"));
        QUrl archive = QUrl::fromLocalFile(m_homePath + QStringLiteral("/Photos.zip/2025"));
        archive.setScheme(QStringLiteral("krarc"));
        QCOMPARE(PaneroPaths::display(archive), QStringLiteral("~/Photos.zip/2025"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("sftp://me@nas/Films"))), QStringLiteral("sftp://me@nas/Films"));
    }

    void outsideHomeIsDriveRoot()
    {
#ifdef Q_OS_WIN
        const QString usr = QDir::rootPath() + QStringLiteral("Windows/System32");
#else
        const QString usr = QStringLiteral("/usr/share");
#endif
        QCOMPARE(PaneroPaths::homeOrDriveRoot(QUrl::fromLocalFile(usr)), QUrl::fromLocalFile(QStorageInfo(usr).rootPath()));
        // a sibling whose name starts like Home is not inside Home
        const QUrl sibling = QUrl::fromLocalFile(QDir::cleanPath(m_homePath) + QStringLiteral("-other"));
        QVERIFY(PaneroPaths::homeOrDriveRoot(sibling) != QUrl::fromLocalFile(QDir::cleanPath(m_homePath)));
    }

    void emptyOrRelativeIsHome()
    {
        // a new tab reports an empty location first ("Malformed URL /." before)
        const QUrl home = QUrl::fromLocalFile(QDir::cleanPath(m_homePath));
        QCOMPARE(PaneroPaths::homeOrDriveRoot(QUrl()), home);
        QCOMPARE(PaneroPaths::homeOrDriveRoot(QUrl(QStringLiteral("."))), home);
    }

    void remoteIsLocationRoot()
    {
        QCOMPARE(PaneroPaths::homeOrDriveRoot(QUrl(QStringLiteral("sftp://user@host/srv/data/x"))),
                 QUrl(QStringLiteral("sftp://user@host/")));
    }

    void archiveIsItsLocalFolder()
    {
        // inside an archive the tree shows the local folders ("krarc:/" is no folder)
#ifdef Q_OS_WIN
        QSKIP("Unix paths");
#endif
        const QUrl home = QUrl::fromLocalFile(QDir::cleanPath(m_homePath));
        QDir(m_homePath).mkpath(QStringLiteral("Downloads"));
        QCOMPARE(PaneroPaths::homeOrDriveRoot(QUrl(QStringLiteral("krarc:") + m_homePath + QStringLiteral("/Downloads/a.zip/sub/"))), home);
        QCOMPARE(PaneroPaths::homeOrDriveRoot(QUrl(QStringLiteral("zip:") + m_homePath + QStringLiteral("/Downloads/a.zip/"))), home);
        const QUrl outside = PaneroPaths::homeOrDriveRoot(QUrl(QStringLiteral("krarc:/usr/share/doc/x.tar.gz/")));
        QVERIFY(outside.isLocalFile());
        QCOMPARE(outside, QUrl::fromLocalFile(QStorageInfo(QStringLiteral("/usr/share/doc")).rootPath()));
    }

    void virtualFolderIsHome()
    {
        const QUrl home = QUrl::fromLocalFile(QDir::cleanPath(m_homePath));
        QCOMPARE(PaneroPaths::homeOrDriveRoot(QUrl(QStringLiteral("virt:/Search results"))), home);
    }

private:
    QTemporaryDir m_home;
    QString m_homePath;
};

QTEST_GUILESS_MAIN(PaneroPathsTest)
#include "paneropathstest.moc"

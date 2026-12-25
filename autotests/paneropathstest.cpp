/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropaths.h"
#include "paneroslowpaths.h"

#include <QDir>
#include <QElapsedTimer>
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
#ifdef Q_OS_WIN
        // as Windows writes them
        QCOMPARE(PaneroPaths::display(QUrl::fromLocalFile(m_homePath)), QDir::toNativeSeparators(m_homePath));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("file:///C:/Data/a%20b/"))), QStringLiteral("C:\\Data\\a b"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("file:///C:/"))), QStringLiteral("C:\\"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("file://server/share/x"))), QStringLiteral("\\\\server\\share\\x"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("trash:/"))), QStringLiteral("Recycle Bin"));
#else
        QCOMPARE(PaneroPaths::display(QUrl::fromLocalFile(m_homePath)), QStringLiteral("~"));
        QCOMPARE(PaneroPaths::display(QUrl::fromLocalFile(m_homePath + QStringLiteral("/Documents/"))), QStringLiteral("~/Documents"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("file:///srv/a%20b"))), QStringLiteral("/srv/a b"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("trash:/"))), QStringLiteral("Trash"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("trash:/0-Old/2024"))), QStringLiteral("Trash/Old/2024"));
#endif
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("virt:/"))), QStringLiteral("Lists"));
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("virt:/Search Results"))), QStringLiteral("Search Results"));
        QUrl archive = QUrl::fromLocalFile(m_homePath + QStringLiteral("/Photos.zip/2025"));
        archive.setScheme(QStringLiteral("krarc"));
#ifdef Q_OS_WIN
        QCOMPARE(PaneroPaths::display(archive), QDir::toNativeSeparators(m_homePath + QStringLiteral("/Photos.zip/2025")));
#else
        QCOMPARE(PaneroPaths::display(archive), QStringLiteral("~/Photos.zip/2025"));
#endif
        QCOMPARE(PaneroPaths::display(QUrl(QStringLiteral("sftp://me@nas/Films"))), QStringLiteral("sftp://me@nas/Films"));
    }

    void whatPeopleType()
    {
        const QString home = QDir::homePath();
        QCOMPARE(PaneroPaths::typed(QStringLiteral("~")), home);
        QCOMPARE(PaneroPaths::typed(QStringLiteral("~/Documents/../Music/")), home + QStringLiteral("/Music"));
        // a name, a path below the folder shown, an address: no place by themselves
        for (const char *other : {"notes.txt", "Documents/letter.odt", "sftp://nas/Films", "", "~backup"})
            QCOMPARE(PaneroPaths::typed(QString::fromLatin1(other)), QString());
#ifdef Q_OS_WIN
        QCOMPARE(PaneroPaths::typed(QStringLiteral("C:\\Data\\a b\\")), QStringLiteral("C:/Data/a b"));
        QCOMPARE(PaneroPaths::typed(QStringLiteral("d:/data")), QStringLiteral("d:/data"));
        QCOMPARE(PaneroPaths::typed(QStringLiteral("D:")), QStringLiteral("D:/"));
        QCOMPARE(PaneroPaths::typed(QStringLiteral("\\\\server\\share\\x")), QStringLiteral("//server/share/x"));
        QCOMPARE(PaneroPaths::typed(QStringLiteral("\\Windows")), QDir::rootPath() + QStringLiteral("Windows"));
        QCOMPARE(PaneroPaths::fromText(QStringLiteral("C:\\Data")), QUrl(QStringLiteral("file:///C:/Data")));
#else
        QCOMPARE(PaneroPaths::typed(QStringLiteral("/srv//films/")), QStringLiteral("/srv/films"));
        QCOMPARE(PaneroPaths::typed(QStringLiteral("C:/Data")), QString());
#endif
    }

    void theTopOfADriveKeepsItsSlash()
    {
#ifdef Q_OS_WIN
        // (a panel's address of it is "file:///C:", and "C:" is the folder this program is in there)
        for (const char *top : {"file:///C:", "file:///C:/", "file:///C:/Data/.."}) {
            QCOMPARE(PaneroPaths::pathOf(QUrl(QString::fromLatin1(top))), QStringLiteral("C:/"));
            QCOMPARE(PaneroPaths::mountPoint(QUrl(QString::fromLatin1(top))), QStringLiteral("C:/"));
            QCOMPARE(PaneroPaths::homeOrDriveRoot(QUrl(QString::fromLatin1(top))), QUrl(QStringLiteral("file:///C:/")));
        }
#else
        QCOMPARE(PaneroPaths::pathOf(QUrl(QStringLiteral("file:///"))), QStringLiteral("/"));
#endif
        QCOMPARE(PaneroPaths::pathOf(QUrl::fromLocalFile(QDir::tempPath() + QStringLiteral("/a b/"))), QDir::tempPath() + QStringLiteral("/a b"));
    }

    void aSharedFolderIsOnAServer()
    {
#ifdef Q_OS_WIN
        QCOMPARE(PaneroSlowPaths::serverMount(QStringLiteral("//nas/Two words/a/b.txt")), QStringLiteral("//nas/Two words"));
        QCOMPARE(PaneroSlowPaths::serverMount(QStringLiteral("\\\\nas\\Films")), QStringLiteral("//nas/Films"));
        QVERIFY(PaneroSlowPaths::mayWait(QStringLiteral("//nas/Films/x")));
        QCOMPARE(PaneroPaths::mountPoint(QUrl(QStringLiteral("file://nas/Films/2026"))), QStringLiteral("//nas/Films"));
        QCOMPARE(PaneroPaths::homeOrDriveRoot(QUrl(QStringLiteral("file://nas/Films/2026"))), QUrl(QStringLiteral("file://nas/Films")));
        // a computer alone, a device, this computer's own disk
        for (const char *other : {"//nas", "//nas/", "//?/C:/x", "//./pipe/x", "C:/Windows", "C:", "a/b", ""})
            QCOMPARE(PaneroSlowPaths::serverMount(QString::fromLatin1(other)), QString());
        // a server that is not there: the answer comes within a moment, not after Windows' half minute
        QElapsedTimer time;
        time.start();
        PaneroSlowPaths::serverAnswers(QStringLiteral("//192.0.2.1/none"));
        QVERIFY2(time.elapsed() < 1000, qPrintable(QString::number(time.elapsed())));
        quint64 size = 0, available = 0;
        QVERIFY(PaneroSlowPaths::serverSpace(QDir::rootPath(), &size, &available));
        QVERIFY(size > 0 && available <= size);
#else
        QCOMPARE(PaneroSlowPaths::serverMount(QStringLiteral("//nas/Films")), QString());
#endif
    }

    void whereTheProgramIs()
    {
        // names on the command line begin where Panero was started; on Windows it leaves that
        // folder, which nobody could delete, and "C:" is the top of the drive
        QTemporaryDir started;
        const QString folder = QFileInfo(started.path()).canonicalFilePath();
        QVERIFY(QDir::setCurrent(folder) && QDir(folder).mkdir(QStringLiteral("Letters")));
        PaneroPaths::leaveStartFolder();
        QCOMPARE(PaneroPaths::startFolder(), folder);
        QCOMPARE(PaneroPaths::fromText(QStringLiteral("Letters"), PaneroPaths::startFolder()), QUrl::fromLocalFile(folder + QStringLiteral("/Letters")));
#ifdef Q_OS_WIN
        QCOMPARE(QDir::currentPath(), QDir::rootPath());
        QCOMPARE(QFileInfo(QDir::rootPath().left(2)).canonicalFilePath(), QDir::rootPath());
        PaneroSlowPaths::setCurrentDir(folder); // a panel shows it
        QCOMPARE(QDir::currentPath(), QDir::rootPath());
#else
        QCOMPARE(QDir::currentPath(), folder);
#endif
        QCOMPARE(PaneroPaths::startFolder(), folder);
        QDir::setCurrent(QDir::rootPath());
    }

    void aSharedFolder()
    {
        for (const char *text : {"\\\\nas\\Films", "//nas/Films/", "nas\\Films", " smb://nas/Films ", "file://nas/Films"})
            QCOMPARE(PaneroPaths::share(QString::fromLatin1(text)), QUrl(QStringLiteral("file://nas/Films")));
        QCOMPARE(PaneroPaths::share(QStringLiteral("smb://nas/Two%20words/a")), QUrl(QStringLiteral("file://nas/Two words/a")));
        QCOMPARE(PaneroPaths::share(QStringLiteral("\\\\localhost\\C$\\Data")), QUrl(QStringLiteral("file://localhost/C$/Data")));
        // a computer alone, a drive, an empty name, words
        for (const char *other : {"", "\\\\", "\\\\nas", "\\\\nas\\", "C:\\Data", "file:///C:/Data", "\\\\nas\\\\Films", "my files/Films"})
            QCOMPARE(PaneroPaths::share(QString::fromLatin1(other)), QUrl());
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

    /// Going up out of an archive: "krarc:/C:/Data" did not exist on Windows.
    void outOfAnArchive()
    {
        QDir(m_homePath).mkpath(QStringLiteral("Packed"));
        QFile file(m_homePath + QStringLiteral("/Packed/a.zip"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        const auto archive = [this](const QString &below) {
            QUrl url = QUrl::fromLocalFile(m_homePath + below);
            url.setScheme(QStringLiteral("krarc"));
            return url;
        };
        QCOMPARE(PaneroPaths::outOfArchive(archive(QStringLiteral("/Packed"))), QUrl::fromLocalFile(m_homePath + QStringLiteral("/Packed")));
        QCOMPARE(PaneroPaths::outOfArchive(archive(QStringLiteral("/Packed/a.zip"))), archive(QStringLiteral("/Packed/a.zip")));
        QCOMPARE(PaneroPaths::outOfArchive(archive(QStringLiteral("/Packed/a.zip/sub"))), archive(QStringLiteral("/Packed/a.zip/sub")));
        const QUrl server(QStringLiteral("sftp://user@host/srv"));
        QCOMPARE(PaneroPaths::outOfArchive(server), server);
        QCOMPARE(PaneroPaths::outOfArchive(QUrl()), QUrl());
        // the folder tree beside it, also when nothing of the path is there
        QCOMPARE(PaneroPaths::homeOrDriveRoot(archive(QStringLiteral("/Packed/a.zip/sub"))), QUrl::fromLocalFile(QDir::cleanPath(m_homePath)));
        QVERIFY(PaneroPaths::homeOrDriveRoot(QUrl(QStringLiteral("krarc:/Q:/gone/a.zip"))).isLocalFile());
    }

    /// The drive button beside the path said "krarc:" in an archive and "virt:" for a list.
    void placeOfTheDriveButton()
    {
        const QString root = QStorageInfo(m_homePath).rootPath();
        QCOMPARE(PaneroPaths::mountPoint(QUrl::fromLocalFile(m_homePath)), root);
        QUrl archive = QUrl::fromLocalFile(m_homePath + QStringLiteral("/Documents/a.zip/sub"));
        for (const char *scheme : {"krarc", "zip", "tar"}) {
            archive.setScheme(QString::fromLatin1(scheme));
            QCOMPARE(PaneroPaths::mountPoint(archive), root);
            QCOMPARE(PaneroPaths::shortPlace(archive), QString());
        }
        QCOMPARE(PaneroPaths::mountPoint(QUrl(QStringLiteral("sftp://user@nas/Films"))), QString());
        QCOMPARE(PaneroPaths::shortPlace(QUrl(QStringLiteral("sftp://user@nas/Films"))), QStringLiteral("nas"));
        QCOMPARE(PaneroPaths::shortPlace(QUrl(QStringLiteral("virt:/Search results"))), QStringLiteral("Lists"));
        QCOMPARE(PaneroPaths::shortPlace(QUrl(QStringLiteral("trash:/"))), PaneroPaths::placeName(QStringLiteral("trash")));
        QUrl phone;
        phone.setScheme(QStringLiteral("mtp"));
        phone.setPath(QStringLiteral("/Galaxy S24/Internal storage/DCIM"));
        QCOMPARE(PaneroPaths::shortPlace(phone), QStringLiteral("Galaxy S24"));
        phone.setPath(QStringLiteral("/"));
        QCOMPARE(PaneroPaths::shortPlace(phone), QStringLiteral("Phones"));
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

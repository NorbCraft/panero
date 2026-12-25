/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The folder trees (sidebar, folder chooser) while other programs change the folders:
// what is deleted leaves the tree, the rest stays.

#include "panerofoldertree.h"
#include "paneroslowpaths.h"

#include <KDirLister>

#include <QDir>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace
{
/// Deletes a folder as another program does; @p again: and makes it again at once.
void deleteFromOutside(const QString &path, bool again)
{
#ifdef Q_OS_WIN
    // In Wine a folder that is watched stays until the watcher lets go of it; what
    // Linux deletes is gone at once, as on Windows.
    if (GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version")) {
        const QString unixPath = qEnvironmentVariable("WINEPREFIX") + QStringLiteral("/drive_c") + path.mid(2);
        QProcess::execute(QStringLiteral("start"),
                          {QStringLiteral("/unix"), QStringLiteral("/bin/sh"), QStringLiteral("-c"),
                           QStringLiteral("rm -rf ") + unixPath + (again ? QStringLiteral("; mkdir ") + unixPath : QString())});
        return;
    }
    const QString native = QDir::toNativeSeparators(path);
    QProcess::execute(QStringLiteral("cmd"), {QStringLiteral("/c"), QStringLiteral("rmdir"), QStringLiteral("/s"), QStringLiteral("/q"), native});
    if (again)
        QDir().mkpath(path);
#else
    QProcess::execute(QStringLiteral("sh"), {QStringLiteral("-c"), again ? QStringLiteral("rm -rf \"$0\"; mkdir \"$0\"") : QStringLiteral("rm -rf \"$0\""), path});
#endif
}
}

class PaneroFolderTreeTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void aFolderIsDeletedByAnotherProgram_data();
    void aFolderIsDeletedByAnotherProgram();
    void aNewFolderAtTheTop();

private:
    QTemporaryDir m_dir;
};

void PaneroFolderTreeTest::initTestCase()
{
    QVERIFY(m_dir.isValid());
}

void PaneroFolderTreeTest::aFolderIsDeletedByAnotherProgram_data()
{
    QTest::addColumn<bool>("again");
    QTest::newRow("deleted") << false;
    QTest::newRow("deleted and made again at once") << true;
}

void PaneroFolderTreeTest::aFolderIsDeletedByAnotherProgram()
{
    QFETCH(bool, again);
    const QDir work(QFileInfo(m_dir.path()).canonicalFilePath());
    QVERIFY(work.mkpath(QStringLiteral("left/docs")) && work.mkpath(QStringLiteral("right/sub")));
    const auto url = [&work](const char *name) {
        return QUrl::fromLocalFile(work.filePath(QLatin1String(name)));
    };

    PaneroFolderModel model(nullptr);
    model.dirLister()->setDirOnlyMode(true);
    // a panel shows the folder (Windows: "C:" without a slash is the folder the program is
    // in, and KIO names the drive so; it took the whole drive for deleted, 2026-12-25)
    PaneroSlowPaths::setCurrentDir(work.filePath(QStringLiteral("right")));
    model.dirLister()->openUrl(QUrl::fromLocalFile(work.path().left(work.path().indexOf(QLatin1Char('/')) + 1))); // "/", "C:/"
    model.expandToUrl(url("left/docs"));
    QTRY_VERIFY(model.indexForUrl(url("left/docs")).isValid());
    model.expandToUrl(url("right/sub"));
    QTRY_VERIFY(model.indexForUrl(url("right/sub")).isValid());
    const int top = model.rowCount();
    QVERIFY(top > 0);
    QTest::qWait(1500);

    deleteFromOutside(work.filePath(QStringLiteral("right")), again);
    QTRY_VERIFY_WITH_TIMEOUT(!model.indexForUrl(url(again ? "right/sub" : "right")).isValid(), 15000);
    QTest::qWait(1500);
    QCOMPARE(model.rowCount(), top);
    QVERIFY(model.indexForUrl(url("left/docs")).isValid());

    // and it comes back
    QVERIFY(work.mkpath(QStringLiteral("right")));
    QTRY_VERIFY_WITH_TIMEOUT(model.indexForUrl(url("right")).isValid(), 15000);
    QCOMPARE(model.rowCount(), top);
}

void PaneroFolderTreeTest::aNewFolderAtTheTop()
{
#ifdef Q_OS_WIN
    const QDir top(QDir::rootPath()); // KDE's watcher does not see the top of a drive
#else
    const QDir top(m_dir.path());
#endif
    PaneroFolderModel model(nullptr);
    model.dirLister()->setDirOnlyMode(true);
    model.dirLister()->openUrl(QUrl::fromLocalFile(top.path()));
    QSignalSpy listed(static_cast<KCoreDirLister *>(model.dirLister()), static_cast<void (KCoreDirLister::*)()>(&KCoreDirLister::completed));
    QVERIFY(listed.wait());
    QTest::qWait(1500);

    const QString name = QStringLiteral("panerofoldertreetest-%1").arg(QCoreApplication::applicationPid());
    if (!top.mkdir(name))
        QSKIP("no folder can be made at the top of the drive");
    const QUrl url = QUrl::fromLocalFile(top.filePath(name));
    const bool shown = QTest::qWaitFor([&]() { return model.indexForUrl(url).isValid(); }, 15000);
    QVERIFY(top.rmdir(name));
    QVERIFY(shown);
    QTRY_VERIFY_WITH_TIMEOUT(!model.indexForUrl(url).isValid(), 15000);
}

QTEST_MAIN(PaneroFolderTreeTest)

#include "panerofoldertreetest.moc"

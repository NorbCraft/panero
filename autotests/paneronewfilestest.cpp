/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ToolKit/paneronewfiles.h"
#include "panerotestwindows.h"

#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <sys/stat.h>

static QString s_home; // the home folder of this test

/// Putting finished files in place (review 3-6, 3-9, 3-20): whole or not at all, and a replaced
/// file is never only in the Trash because a later step failed. Temporary HOME, no D-Bus.
class PaneroNewFilesTest : public QObject
{
    Q_OBJECT

private:
    static bool write(const QString &path, const QByteArray &content)
    {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
    }
    static QByteArray read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    static QStringList list(const QString &folder)
    {
        return QDir(folder).entryList(QDir::Files | QDir::Hidden, QDir::Name);
    }
    static QStringList trashed()
    {
#ifdef Q_OS_WIN
        return PaneroTestWindows::recycled(s_home);
#else
        return list(qEnvironmentVariable("XDG_DATA_HOME") + QStringLiteral("/Trash/files"));
#endif
    }
    PaneroNewFiles::Placed place(const QVector<PaneroNewFiles::File> &files, bool keep, const QStringList &replace)
    {
        PaneroNewFiles::Placed result;
        QEventLoop loop;
        QTimer::singleShot(20000, &loop, &QEventLoop::quit);
        PaneroNewFiles::place(files, keep, replace, this, [&](const PaneroNewFiles::Placed &placed) {
            result = placed;
            loop.quit();
        });
        loop.exec();
        return result;
    }
    static QString takeBack(const PaneroNewFiles::Placed &placed)
    {
        QString result = QStringLiteral("no answer");
        QEventLoop loop;
        QTimer::singleShot(20000, &loop, &QEventLoop::quit);
        PaneroNewFiles::takeBack(placed, [&](const QString &error) {
            result = error;
            loop.quit();
        });
        if (result == QLatin1String("no answer")) // (it may answer at once)
            loop.exec();
        return result;
    }

private Q_SLOTS:
    void newFileLikeAnyOther()
    {
        QTemporaryDir dir;
        const QString staged = PaneroNewFiles::stagedName(dir.path(), QStringLiteral("test"), QStringLiteral("txt"));
        QVERIFY(write(staged, "new"));
        QFile::setPermissions(staged, QFile::ReadOwner | QFile::WriteOwner);
        const auto placed = place({{staged, dir.filePath(QStringLiteral("a.txt"))}}, false, {});
        QVERIFY2(placed.error.isEmpty(), qPrintable(placed.error));
        QCOMPARE(placed.paths(), QStringList{dir.filePath(QStringLiteral("a.txt"))});
        QCOMPARE(list(dir.path()), QStringList{QStringLiteral("a.txt")});
        QVERIFY(write(dir.filePath(QStringLiteral("plain")), ""));
        struct stat made, plain; // readable by others as the umask says
        QCOMPARE(::stat(QFile::encodeName(placed.paths().first()).constData(), &made), 0);
        QCOMPARE(::stat(QFile::encodeName(dir.filePath(QStringLiteral("plain"))).constData(), &plain), 0);
        QCOMPARE(int(made.st_mode), int(plain.st_mode));
    }

    void keepsAnExistingFile()
    {
        QTemporaryDir dir;
        const QString target = dir.filePath(QStringLiteral("a.txt"));
        QVERIFY(write(target, "old"));
        const QString staged = PaneroNewFiles::stagedName(dir.path(), QStringLiteral("test"), QStringLiteral("txt"));
        QVERIFY(write(staged, "new"));
        const auto placed = place({{staged, target}}, true, {});
        QCOMPARE(placed.paths(), QStringList{dir.filePath(QStringLiteral("a (2).txt"))});
        QCOMPARE(read(target), QByteArray("old"));
        // the same without keeping, and nobody asked: not replaced
        QVERIFY(write(staged, "newer"));
        const auto refused = place({{staged, target}}, false, {});
        QVERIFY(!refused.error.isEmpty());
        QCOMPARE(read(target), QByteArray("old"));
        QCOMPARE(list(dir.path()), (QStringList{QStringLiteral("a (2).txt"), QStringLiteral("a.txt")}));
#ifndef Q_OS_WIN // (Qt's links are shortcut files there)
        // review 3-24: a link whose file is gone has its name, too
        const QString link = dir.filePath(QStringLiteral("b.txt"));
        QVERIFY(QFile::link(dir.filePath(QStringLiteral("gone.txt")), link));
        QVERIFY(PaneroNewFiles::taken(link));
        QVERIFY(!PaneroNewFiles::taken(dir.filePath(QStringLiteral("gone.txt"))));
        QVERIFY(write(staged, "beside"));
        QCOMPARE(place({{staged, link}}, true, {}).paths(), QStringList{dir.filePath(QStringLiteral("b (2).txt"))});
        QVERIFY(QFileInfo(link).isSymLink());
#endif
    }

    void replacesAndUndoes()
    {
        USES_RECYCLE_BIN(s_home);
        const QString work = s_home + QStringLiteral("/replace");
        QVERIFY(QDir().mkpath(work));
        const QString target = work + QStringLiteral("/a.txt");
        QVERIFY(write(target, "old"));
        const QString staged = PaneroNewFiles::stagedName(work, QStringLiteral("test"), QStringLiteral("txt"));
        QVERIFY(write(staged, "new"));
        const auto placed = place({{staged, target}}, false, {target});
        QVERIFY2(placed.error.isEmpty(), qPrintable(placed.error));
        QCOMPARE(read(target), QByteArray("new"));
        QCOMPARE(trashed().size(), 1);
#ifndef Q_OS_WIN
        QCOMPARE(trashed().first(), QStringLiteral("a.txt"));
#endif
        QCOMPARE(takeBack(placed), QString());
        QCOMPARE(read(target), QByteArray("old"));
        QCOMPARE(trashed().size(), 1); // the new one now

        // changed since: it stays, and the user is told
        QVERIFY(write(staged, "again"));
        const auto second = place({{staged, target}}, false, {target});
        QVERIFY2(second.error.isEmpty(), qPrintable(second.error));
        QVERIFY(write(target, "changed since"));
        const QString error = takeBack(second);
        QVERIFY2(error.contains(QStringLiteral("a.txt")), qPrintable(error));
        QCOMPARE(read(target), QByteArray("changed since"));
    }

    void nothingChangesWhenOneFails()
    {
        USES_RECYCLE_BIN(s_home);
        const QString work = s_home + QStringLiteral("/fail");
        QVERIFY(QDir().mkpath(work));
        const QString first = work + QStringLiteral("/1.txt");
        const QString second = work + QStringLiteral("/2.txt");
        const QString third = work + QStringLiteral("/3.txt");
        QVERIFY(write(first, "old 1"));
        QVERIFY(write(second, "old 2"));
        QVERIFY(write(third, "nobody asked about this one"));
        QVector<PaneroNewFiles::File> files;
        for (const QString &target : {first, second, third}) {
            const QString staged = PaneroNewFiles::stagedName(work, QStringLiteral("test"), QStringLiteral("txt"));
            QVERIFY(write(staged, "new"));
            files.append({staged, target});
        }
        const int before = trashed().size();
        const auto placed = place(files, false, {first, second});
        QVERIFY(placed.error.contains(QStringLiteral("3.txt")));
        QVERIFY(placed.files.isEmpty() && placed.replaced.isEmpty());
        QCOMPARE(read(first), QByteArray("old 1"));
        QCOMPARE(read(second), QByteArray("old 2"));
        QCOMPARE(read(third), QByteArray("nobody asked about this one"));
        QCOMPARE(list(work), (QStringList{QStringLiteral("1.txt"), QStringLiteral("2.txt"), QStringLiteral("3.txt")}));
        QCOMPARE(trashed().size(), before);
    }
};

int main(int argc, char **argv)
{
    qputenv("DBUS_SESSION_BUS_ADDRESS", "disabled:");
    qputenv("KDE_FORK_SLAVES", "1");
    // (not below /tmp when that is another drive: the Trash would be there)
    QTemporaryDir home(QDir::currentPath() + QStringLiteral("/newfiles-XXXXXX"));
    s_home = home.path();
    qputenv("HOME", home.path().toLocal8Bit());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/data")).toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/config")).toLocal8Bit());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/cache")).toLocal8Bit());
    QApplication app(argc, argv);
    PaneroNewFilesTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "paneronewfilestest.moc"

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Windows: files that only an administrator may change (D-077 W12). The question itself needs
// a person; here Windows' file operation works in ordinary folders, where it asks nothing.

#include "../app/TextTool/panerotextwriter.h"
#include "../app/ToolKit/paneroaccess.h"
#include "../app/ToolKit/panerorecyclebin.h"
#include "../app/windows/paneroadminfiles.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include <windows.h>
// (after windows.h)
#include <aclapi.h>
#include <sddl.h>

using PaneroAdminFiles::Progress;
using PaneroAdminFiles::Result;
using PaneroAdminFiles::Step;

namespace
{
QByteArray content(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("(cannot be read)");
}

bool make(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

bool isWine()
{
    return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
}

/// icacls PATH /deny … and back
bool rights(const QString &path, const QStringList &change)
{
    return QProcess::execute(QStringLiteral("icacls"), QStringList{QDir::toNativeSeparators(path)} + change) == 0;
}

/// The rights of a file as text, those of its folder included.
QString rightsOf(const QString &path)
{
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetNamedSecurityInfoW(QDir::toNativeSeparators(path).toStdWString().c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, nullptr, nullptr, &descriptor) != ERROR_SUCCESS)
        return QString();
    LPWSTR text = nullptr;
    ConvertSecurityDescriptorToStringSecurityDescriptorW(descriptor, SDDL_REVISION_1, DACL_SECURITY_INFORMATION, &text, nullptr);
    const QString found = QString::fromWCharArray(text);
    LocalFree(text);
    LocalFree(descriptor);
    return found;
}
}

class PaneroAdminFilesTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // MSYS2's shell switches on an administrator's rights to read and write past every
        // file's own (backup and restore), and the test gets them from it; Panero has them not
        HANDLE token = nullptr;
        QVERIFY(OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token));
        for (const wchar_t *name : {L"SeBackupPrivilege", L"SeRestorePrivilege"}) {
            TOKEN_PRIVILEGES off{};
            off.PrivilegeCount = 1;
            if (LookupPrivilegeValueW(nullptr, name, &off.Privileges[0].Luid))
                AdjustTokenPrivileges(token, FALSE, &off, 0, nullptr, nullptr);
        }
        CloseHandle(token);
    }

    void init()
    {
        m_dir.reset(new QTemporaryDir);
        QVERIFY(m_dir->isValid());
        QVERIFY(QDir(m_dir->path()).mkpath(QStringLiteral("from")));
        QVERIFY(QDir(m_dir->path()).mkpath(QStringLiteral("to")));
        QVERIFY(make(at("from/one.txt"), "one"));
        QVERIFY(make(at("from/two.txt"), "two"));
    }

    void whatTheUserMayDo()
    {
        QVERIFY(PaneroAccess::mayAdd(at("to")));
        QVERIFY(PaneroAccess::mayAdd(at("to"), true));
        QVERIFY(PaneroAccess::mayWrite(at("from/one.txt")));
        QVERIFY(PaneroAccess::mayRemove(at("from/one.txt")));
        const QVector<Step> copy{Step{Step::Copy, at("from/one.txt"), at("to"), QString()}};
        QVERIFY(!PaneroAdminFiles::needed(copy));
        if (isWine())
            QSKIP("Wine does not enforce rights");

        // no new files in the folder, but new folders, as in "C:\"
        QVERIFY(rights(at("to"), {QStringLiteral("/deny"), QStringLiteral("*S-1-1-0:(WD)")}));
        const bool files = PaneroAccess::mayAdd(at("to"));
        const bool folders = PaneroAccess::mayAdd(at("to"), true);
        const bool neededForFile = PaneroAdminFiles::needed(copy);
        const bool neededForFolder = PaneroAdminFiles::needed({Step{Step::NewFolder, at("to"), QString(), QStringLiteral("new")}});
        const bool neededFromHere = PaneroAdminFiles::needed({Step{Step::Move, at("from/one.txt"), at("from"), QStringLiteral("other.txt")}});
        QVERIFY(rights(at("to"), {QStringLiteral("/remove:d"), QStringLiteral("*S-1-1-0")}));
        QVERIFY(!files);
        QVERIFY(folders);
        QVERIFY(neededForFile);
        QVERIFY(!neededForFolder);
        QVERIFY(!neededFromHere);

        // a file that must not be written
        QVERIFY(rights(at("from/one.txt"), {QStringLiteral("/deny"), QStringLiteral("*S-1-1-0:(WD)")}));
        const bool write = PaneroAccess::mayWrite(at("from/one.txt"));
        QVERIFY(rights(at("from/one.txt"), {QStringLiteral("/remove:d"), QStringLiteral("*S-1-1-0")}));
        QVERIFY(!write);

        // an item that must not go: by its own rights, and those of its folder
        QVERIFY(rights(at("from/one.txt"), {QStringLiteral("/deny"), QStringLiteral("*S-1-1-0:(DE)")}));
        QVERIFY(rights(at("from"), {QStringLiteral("/deny"), QStringLiteral("*S-1-1-0:(DC)")}));
        const bool remove = PaneroAccess::mayRemove(at("from/one.txt"));
        const bool neededForRename = PaneroAdminFiles::needed({Step{Step::Rename, at("from/one.txt"), QString(), QStringLiteral("uno.txt")}});
        const bool neededForTrash = PaneroAdminFiles::needed({Step{Step::Trash, at("from/one.txt"), QString(), QString()}});
        QVERIFY(rights(at("from"), {QStringLiteral("/remove:d"), QStringLiteral("*S-1-1-0")}));
        QVERIFY(rights(at("from/one.txt"), {QStringLiteral("/remove:d"), QStringLiteral("*S-1-1-0")}));
        QVERIFY(!remove);
        QVERIFY(neededForRename);
        QVERIFY(neededForTrash);
        // gone or in use has nothing to do with rights
        QVERIFY(PaneroAccess::mayRemove(at("from/nothing.txt")));
    }

    void copyAndBack()
    {
        if (isWine())
            QSKIP("Wine has no file operation of Explorer's");
        QVERIFY(QDir(m_dir->path()).mkpath(QStringLiteral("from/folder/inner")));
        QVERIFY(make(at("from/folder/inner/deep.txt"), "deep"));
        const Result done = run({Step{Step::Copy, at("from/one.txt"), at("to"), QString()},
                                 Step{Step::Copy, at("from/folder"), at("to"), QString()}});
        QCOMPARE(content(at("to/one.txt")), QByteArray("one"));
        QCOMPARE(content(at("to/folder/inner/deep.txt")), QByteArray("deep"));
        QCOMPARE(content(at("from/one.txt")), QByteArray("one"));
        QCOMPARE(done.back.size(), 2); // (what is inside the folder is no step of its own)
        QCOMPARE(int(done.back.first().kind), int(Step::Trash));
        QCOMPARE(done.back.first().path, at("to/folder")); // the last one first
        run(done.back);
        QVERIFY(QDir(at("to")).isEmpty());
    }

    void aNewName()
    {
        if (isWine())
            QSKIP("Wine has no file operation of Explorer's");
        const Result done = run({Step{Step::Copy, at("from/one.txt"), at("to"), QStringLiteral("Größe 1.txt")}});
        QCOMPARE(content(at("to/Größe 1.txt")), QByteArray("one"));
        QCOMPARE(done.back.size(), 1);
        QCOMPARE(done.back.first().path, at("to/Größe 1.txt"));
    }

    void moveAndBack()
    {
        if (isWine())
            QSKIP("Wine has no file operation of Explorer's");
        const Result done = run({Step{Step::Move, at("from/one.txt"), at("to"), QString()}, Step{Step::Move, at("from/two.txt"), at("to"), QString()}});
        QCOMPARE(content(at("to/one.txt")), QByteArray("one"));
        QVERIFY(!QFile::exists(at("from/one.txt")));
        run(done.back);
        QCOMPARE(content(at("from/one.txt")), QByteArray("one"));
        QCOMPARE(content(at("from/two.txt")), QByteArray("two"));
        QVERIFY(QDir(at("to")).isEmpty());
    }

    void renameAndBack()
    {
        if (isWine())
            QSKIP("Wine has no file operation of Explorer's");
        const Result done = run({Step{Step::Rename, at("from/one.txt"), QString(), QStringLiteral("uno.txt")}});
        QCOMPARE(content(at("from/uno.txt")), QByteArray("one"));
        QVERIFY(!QFile::exists(at("from/one.txt")));
        run(done.back);
        QCOMPARE(content(at("from/one.txt")), QByteArray("one"));
    }

    void newFolderAndBack()
    {
        if (isWine())
            QSKIP("Wine has no file operation of Explorer's");
        const Result done = run({Step{Step::NewFolder, at("to"), QString(), QStringLiteral("New")}});
        QVERIFY(QFileInfo(at("to/New")).isDir());
        QCOMPARE(done.back.size(), 1);
        QCOMPARE(done.back.first().path, at("to/New"));
    }

    void trashAndBack()
    {
        if (isWine())
            QSKIP("Wine has no file operation of Explorer's");
        const Result done = run({Step{Step::Trash, at("from/one.txt"), QString(), QString()}});
        QVERIFY(!QFile::exists(at("from/one.txt")));
        QCOMPARE(done.back.size(), 1);
        Step back = done.back.first();
        qInfo() << "in the Recycle Bin:" << back.path;
        QCOMPARE(QDir(back.folder).filePath(back.name), at("from/one.txt"));
        if (back.path.isEmpty())
            back.path = PaneroRecycleBin::findRecycled(PaneroRecycleBin::Item{at("from/one.txt"), QString(), QDateTime()});
        QVERIFY(!back.path.isEmpty());
        run({back});
        QCOMPARE(content(at("from/one.txt")), QByteArray("one"));
    }

    void deleteForGood()
    {
        if (isWine())
            QSKIP("Wine has no file operation of Explorer's");
        const Result done = run({Step{Step::Delete, at("from/one.txt"), QString(), QString()}});
        QVERIFY(!QFile::exists(at("from/one.txt")));
        QVERIFY(QFile::exists(at("from/two.txt")));
        QVERIFY(done.back.isEmpty());
    }

    /// Undo must not take what was there before.
    void overAnotherFile()
    {
        if (isWine())
            QSKIP("Wine has no file operation of Explorer's");
        QVERIFY(make(at("to/one.txt"), "before"));
        const Result done = run({Step{Step::Copy, at("from/one.txt"), at("to"), QString()}}, true);
        QCOMPARE(content(at("to/one.txt")), QByteArray("one"));
        QVERIFY(done.back.isEmpty());
    }

    void stopped()
    {
        if (isWine())
            QSKIP("Wine has no file operation of Explorer's");
        Progress progress;
        progress.stop = true;
        const Result done = PaneroAdminFiles::run({Step{Step::Copy, at("from/one.txt"), at("to"), QString()}}, false, 0, &progress);
        QVERIFY(done.stopped);
        QVERIFY(done.error.isEmpty());
        QVERIFY(!QFile::exists(at("to/one.txt")));
    }

    void nothingThere()
    {
        const Result done = PaneroAdminFiles::run({Step{Step::Copy, at("from/nothing.txt"), at("to"), QString()}}, false, 0);
        QVERIFY(!done.stopped);
        QVERIFY(!done.error.isEmpty());
    }

    /// Panero Text: the new text is in the file, which keeps its own rights.
    void textIntoAFile()
    {
        if (isWine())
            QSKIP("Wine has no file operation of Explorer's");
        const QString path = at("from/one.txt");
        QVERIFY(rights(path, {QStringLiteral("/grant"), QStringLiteral("*S-1-5-32-545:(R)")}));
        const QString before = rightsOf(path);
        PaneroTextWriter::Written written = PaneroTextWriter::writeAsAdministrator("one\r\ntwo\r\n", PaneroSafeWriter::snapshot(path), QString(), 0);
        QCOMPARE(int(written.outcome), int(PaneroTextWriter::Written::Done));
        QCOMPARE(content(path), QByteArray("one\r\ntwo\r\n"));
        QCOMPARE(rightsOf(path), before);
        QVERIFY(!PaneroSafeWriter::changed(written.now));

        // changed by somebody else meanwhile: it stays as it is
        const PaneroSafeWriter::Original original = written.now;
        QVERIFY(make(path, "somebody else"));
        written = PaneroTextWriter::writeAsAdministrator("mine", original, QString(), 0);
        QCOMPARE(int(written.outcome), int(PaneroTextWriter::Written::Changed));
        QCOMPARE(content(path), QByteArray("somebody else"));

        // deleted meanwhile: it is written anew
        QVERIFY(QFile::remove(path));
        written = PaneroTextWriter::writeAsAdministrator("anew", original, path, 0);
        QCOMPARE(int(written.outcome), int(PaneroTextWriter::Written::Done));
        QCOMPARE(content(path), QByteArray("anew"));
    }

private:
    QString at(const char *name) const { return m_dir->filePath(QString::fromUtf8(name)); }
    static Result run(const QVector<Step> &steps, bool replace = false)
    {
        const Result done = PaneroAdminFiles::run(steps, replace, 0);
        if (done.stopped || !done.error.isEmpty())
            QTest::qFail(qPrintable(QStringLiteral("stopped %1, error %2").arg(done.stopped).arg(done.error)), __FILE__, __LINE__);
        return done;
    }

    QScopedPointer<QTemporaryDir> m_dir;
};

QTEST_GUILESS_MAIN(PaneroAdminFilesTest)

#include "paneroadminfilestest.moc"

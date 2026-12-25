/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosafewriter.h"

#include "paneroaccess.h"

#include <KLocalizedString>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>

#include <cerrno>
#include <cstring>
#ifdef Q_OS_WIN
#include <io.h>
#include <windows.h>
// (after windows.h)
#include <aclapi.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef Q_OS_LINUX
#include <linux/fs.h>
#include <sys/syscall.h>
#include <sys/xattr.h>
#endif

namespace
{
#ifdef Q_OS_WIN
constexpr int LockedMs = 1500; ///< how long a file may be held by a virus scanner or the search index

std::wstring native(const QString &path)
{
    return QDir::toNativeSeparators(path).toStdWString();
}

/// MoveFileEx, tried again while another program holds one of the files for a moment: 0, or
/// Windows' error.
DWORD moveFile(const QString &from, const QString &to, DWORD flags)
{
    const std::wstring source = native(from);
    const std::wstring target = native(to);
    for (int waited = 0;; waited += 50) {
        if (MoveFileExW(source.c_str(), target.c_str(), flags | MOVEFILE_WRITE_THROUGH))
            return 0;
        const DWORD error = GetLastError();
        const bool held = error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION || error == ERROR_ACCESS_DENIED;
        if (!held || waited >= LockedMs)
            return error;
        Sleep(50);
    }
}

/// What Windows says about @p error, for the message.
QString reason(DWORD error)
{
    if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION)
        return i18n("Another program has the file open.");
    return qt_error_string(int(error));
}

/// The rights that were given to the file itself (those of its folder come by themselves).
void copyRights(const std::wstring &from, const std::wstring &to)
{
    PACL list = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetNamedSecurityInfoW(from.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &list, nullptr, &descriptor) != ERROR_SUCCESS)
        return;
    SECURITY_DESCRIPTOR_CONTROL control = 0;
    DWORD revision = 0;
    GetSecurityDescriptorControl(descriptor, &control, &revision);
    const bool alone = control & SE_DACL_PROTECTED;
    bool own = alone;
    for (DWORD i = 0; list && !own && i < list->AceCount; ++i) {
        ACE_HEADER *entry = nullptr;
        own = GetAce(list, i, reinterpret_cast<LPVOID *>(&entry)) && !(entry->AceFlags & INHERITED_ACE);
    }
    if (own) {
        SetNamedSecurityInfoW(const_cast<LPWSTR>(to.c_str()), SE_FILE_OBJECT,
                              DACL_SECURITY_INFORMATION | (alone ? PROTECTED_DACL_SECURITY_INFORMATION : UNPROTECTED_DACL_SECURITY_INFORMATION),
                              nullptr, nullptr, list, nullptr);
    }
    LocalFree(descriptor);
}

/// The small streams beside the content, such as "downloaded from the internet".
void copyStreams(const std::wstring &from, const std::wstring &to)
{
    WIN32_FIND_STREAM_DATA stream;
    const HANDLE find = FindFirstStreamW(from.c_str(), FindStreamInfoStandard, &stream, 0);
    if (find == INVALID_HANDLE_VALUE)
        return;
    do {
        const std::wstring name = stream.cStreamName;
        if (name == L"::$DATA" || stream.StreamSize.QuadPart > 1024 * 1024)
            continue;
        QFile source(QString::fromStdWString(from + name));
        QFile target(QString::fromStdWString(to + name));
        if (source.open(QIODevice::ReadOnly) && target.open(QIODevice::WriteOnly))
            target.write(source.readAll());
    } while (FindNextStreamW(find, &stream));
    FindClose(find);
}
#endif

/// Renames @p staged to @p target, which must not exist: 0, or the errno (EEXIST: it does).
int renameToNew(const QString &staged, const QString &target)
{
#ifdef Q_OS_WIN
    const DWORD error = moveFile(staged, target, 0);
    if (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS)
        return EEXIST;
    return error == 0 ? 0 : error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION ? EACCES : EIO;
#else
    const QByteArray from = QFile::encodeName(staged);
    const QByteArray to = QFile::encodeName(target);
#if defined(Q_OS_LINUX) && defined(SYS_renameat2)
    if (::syscall(SYS_renameat2, AT_FDCWD, from.constData(), AT_FDCWD, to.constData(), RENAME_NOREPLACE) == 0)
        return 0;
    if (errno != EINVAL && errno != ENOSYS) // (some network and FUSE drives do not know it)
        return errno;
#endif
    struct stat there;
    if (::lstat(to.constData(), &there) == 0)
        return EEXIST;
    return ::rename(from.constData(), to.constData()) == 0 ? 0 : errno;
#endif
}

/// Renames @p staged over @p target in one step (no moment without @p target).
bool replaceFile(const QString &staged, const QString &target, QString *error)
{
#ifdef Q_OS_WIN
    const DWORD failed = moveFile(staged, target, MOVEFILE_REPLACE_EXISTING);
    if (failed)
        *error = reason(failed);
    return failed == 0;
#else
    if (::rename(QFile::encodeName(staged).constData(), QFile::encodeName(target).constData()) == 0)
        return true;
    *error = QString::fromLocal8Bit(std::strerror(errno));
    return false;
#endif
}
}

PaneroSafeWriter::Original PaneroSafeWriter::snapshot(const QString &path)
{
    Original original;
    const QFileInfo file(path);
    original.path = file.canonicalFilePath();
    if (original.path.isEmpty())
        return original;
    original.size = file.size();
    original.modified = file.lastModified();
    return original;
}

bool PaneroSafeWriter::changed(const Original &original)
{
    const QFileInfo current(original.path);
    return !current.isFile() || current.size() != original.size || current.lastModified() != original.modified;
}

bool PaneroSafeWriter::readOnly(const QString &path)
{
    return QFileInfo::exists(path) && !PaneroAccess::mayWrite(path);
}

PaneroSafeWriter::State PaneroSafeWriter::look(const Original &original, const QString &prefix)
{
    State state;
    state.changed = changed(original);
    state.there = QFileInfo::exists(original.path);
    state.readOnly = readOnly(original.path);
    if (!prefix.isEmpty() && !state.changed && !state.readOnly) {
        state.staged = stage(QFileInfo(original.path).absolutePath(), prefix);
        if (state.staged->open()) {
            release(*state.staged);
            state.staged->moveToThread(QCoreApplication::instance()->thread());
        } else {
            state.staged.clear();
        }
    }
    return state;
}

QSharedPointer<QTemporaryFile> PaneroSafeWriter::stage(const QString &folder, const QString &prefix)
{
    return QSharedPointer<QTemporaryFile>::create(QDir(folder).filePath(prefix + QStringLiteral("XXXXXX")));
}

QString PaneroSafeWriter::release(QTemporaryFile &staged)
{
    staged.close();
#ifdef Q_OS_WIN
    // close() keeps the file open, and Windows renames no open file: a rename by Qt closes it
    const QString name = staged.fileName();
    if (!name.isEmpty() && !name.endsWith(QLatin1Char('~')))
        staged.rename(name + QLatin1Char('~'));
#endif
    return staged.fileName();
}

bool PaneroSafeWriter::syncFile(const QString &path)
{
#ifdef Q_OS_WIN
    QFile file(path);
    // (ExistingOnly: a staged file that is gone must not become an empty one)
    return file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly) && _commit(file.handle()) == 0;
#else
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    const bool synced = ::fsync(fd) == 0;
    ::close(fd);
    return synced;
#endif
}

bool PaneroSafeWriter::syncFolder(const QString &folder)
{
#ifdef Q_OS_WIN
    Q_UNUSED(folder);
    return true; // NTFS orders the rename itself
#else
    const int fd = ::open(QFile::encodeName(folder).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0)
        return false;
    const bool synced = ::fsync(fd) == 0;
    ::close(fd);
    return synced;
#endif
}

void PaneroSafeWriter::copyAttributes(const QString &from, const QString &to)
{
#ifdef Q_OS_LINUX
    const QByteArray source = QFile::encodeName(from);
    const QByteArray target = QFile::encodeName(to);
    ssize_t size = ::listxattr(source.constData(), nullptr, 0);
    if (size <= 0)
        return;
    QByteArray names(int(size), '\0');
    size = ::listxattr(source.constData(), names.data(), size_t(names.size()));
    if (size <= 0)
        return;
    for (const QByteArray &name : names.left(int(size)).split('\0')) {
        if (!name.startsWith("user.") && name != "system.posix_acl_access")
            continue;
        const ssize_t length = ::getxattr(source.constData(), name.constData(), nullptr, 0);
        if (length < 0)
            continue;
        QByteArray value(int(length), '\0');
        const ssize_t read = ::getxattr(source.constData(), name.constData(), value.data(), size_t(value.size()));
        if (read >= 0)
            ::setxattr(target.constData(), name.constData(), value.constData(), size_t(read), 0);
    }
#elif defined(Q_OS_WIN)
    const std::wstring source = native(from);
    const std::wstring target = native(to);
    copyRights(source, target);
    copyStreams(source, target);
    const DWORD attributes = GetFileAttributesW(source.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES)
        SetFileAttributesW(target.c_str(), attributes & (FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED));
#else
    Q_UNUSED(from);
    Q_UNUSED(to);
#endif
}

void PaneroSafeWriter::giveNewFileMode(const QString &path)
{
#ifdef Q_OS_LINUX
    // umask() can only be read by setting it, for the whole process: /proc has it since Linux 4.7
    static const mode_t mask = []() -> mode_t {
        QFile status(QStringLiteral("/proc/self/status"));
        if (status.open(QIODevice::ReadOnly)) {
            const QList<QByteArray> lines = status.readAll().split('\n');
            for (const QByteArray &line : lines) {
                bool ok = false;
                const uint value = line.startsWith("Umask:") ? line.mid(6).trimmed().toUInt(&ok, 8) : 0;
                if (ok)
                    return mode_t(value);
            }
        }
        return 022;
    }();
    ::chmod(QFile::encodeName(path).constData(), 0666 & ~mask);
#elif !defined(Q_OS_WIN)
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
#else
    Q_UNUSED(path);
#endif
}

bool PaneroSafeWriter::renameOver(const QString &staged, const QString &target)
{
    QString error;
    return replaceFile(staged, target, &error);
}

PaneroSafeWriter::Commit PaneroSafeWriter::giveName(const QString &staged, const QString &target)
{
    Commit result;
    if (const int error = renameToNew(staged, target)) {
        result.outcome = error == EEXIST ? Outcome::Exists : Outcome::NotReplaced;
        result.detail = QString::fromLocal8Bit(std::strerror(error));
        return result;
    }
    syncFolder(QFileInfo(target).absolutePath());
    return result;
}

PaneroSafeWriter::Commit PaneroSafeWriter::create(QTemporaryFile &staged, const QString &target)
{
    Commit result;
    const QString name = release(staged);
    giveNewFileMode(name);
    if (!syncFile(name)) {
        result.outcome = Outcome::NotWritten;
        return result;
    }
    result = giveName(name, target);
    if (result.outcome == Outcome::Done)
        staged.setAutoRemove(false);
    return result;
}

PaneroSafeWriter::Commit PaneroSafeWriter::commit(QTemporaryFile &staged, const Original &original)
{
    Commit result;
    const QString name = release(staged);
    if (!syncFile(name)) {
        result.outcome = Outcome::NotWritten;
        return result;
    }
    if (changed(original)) {
        result.outcome = Outcome::Changed;
        return result;
    }
    if (readOnly(original.path)) {
        result.outcome = Outcome::ReadOnly;
        return result;
    }
    QFile::setPermissions(name, QFile::permissions(original.path));
    copyAttributes(original.path, name);
    if (!replaceFile(name, original.path, &result.detail)) {
        result.outcome = Outcome::NotReplaced;
        return result;
    }
    staged.setAutoRemove(false);
    syncFolder(QFileInfo(original.path).absolutePath());
    return result;
}

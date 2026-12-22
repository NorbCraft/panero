/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosafewriter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>

#include <cerrno>
#include <cstring>
#ifdef Q_OS_WIN
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif
#ifdef Q_OS_LINUX
#include <sys/xattr.h>
#endif

namespace
{
/// Renames @p staged over @p target in one step (no moment without @p target).
bool replaceFile(const QString &staged, const QString &target, QString *error)
{
#ifdef Q_OS_WIN
    if (MoveFileExW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(staged).utf16()),
                    reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(target).utf16()),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    *error = QStringLiteral("error %1").arg(GetLastError());
    return false;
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

QSharedPointer<QTemporaryFile> PaneroSafeWriter::stage(const QString &folder, const QString &prefix)
{
    return QSharedPointer<QTemporaryFile>::create(QDir(folder).filePath(prefix + QStringLiteral("XXXXXX")));
}

bool PaneroSafeWriter::syncFile(const QString &path)
{
#ifdef Q_OS_WIN
    QFile file(path);
    return file.open(QIODevice::ReadWrite) && _commit(file.handle()) == 0;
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
#else
    Q_UNUSED(from);
    Q_UNUSED(to);
#endif
}

PaneroSafeWriter::Commit PaneroSafeWriter::commit(QTemporaryFile &staged, const Original &original)
{
    Commit result;
    const QString name = staged.fileName();
    staged.close();
    if (!syncFile(name)) {
        result.outcome = Outcome::NotWritten;
        return result;
    }
    if (changed(original)) {
        result.outcome = Outcome::Changed;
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

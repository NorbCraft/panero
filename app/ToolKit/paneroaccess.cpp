/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroaccess.h"

#include <QDir>
#include <QFileInfo>

#ifdef Q_OS_WIN
#include <windows.h>

namespace
{
/// Windows refuses the right. Any other reason (gone, in use) is not about rights.
bool refused(const QString &path, DWORD right, DWORD flags = 0)
{
    const std::wstring native = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()).toStdWString();
    // (the first flag: folders, too)
    const HANDLE item = CreateFileW(native.c_str(), right, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_BACKUP_SEMANTICS | flags, nullptr);
    if (item == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_ACCESS_DENIED;
    CloseHandle(item);
    return false;
}
}

bool PaneroAccess::mayWrite(const QString &file)
{
    const QFileInfo info(file);
    if (info.isDir())
        return mayAdd(file);
    return info.isWritable() && !refused(file, FILE_WRITE_DATA);
}

bool PaneroAccess::mayAdd(const QString &folder, bool folders)
{
    // (a folder's read-only mark is Explorer's, for its looks: it forbids nothing)
    return QFileInfo(folder).isDir() && !refused(folder, folders ? FILE_ADD_SUBDIRECTORY : FILE_ADD_FILE);
}

bool PaneroAccess::mayRemove(const QString &path)
{
    // the item itself, not what a link points to; its folder's right counts as well
    return !refused(path, DELETE, FILE_FLAG_OPEN_REPARSE_POINT);
}
#else
bool PaneroAccess::mayWrite(const QString &file)
{
    return QFileInfo(file).isWritable();
}

bool PaneroAccess::mayAdd(const QString &folder, bool folders)
{
    Q_UNUSED(folders)
    return QFileInfo(folder).isWritable();
}

bool PaneroAccess::mayRemove(const QString &path)
{
    return QFileInfo(QFileInfo(path).absolutePath()).isWritable();
}
#endif

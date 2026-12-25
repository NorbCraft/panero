/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTESTWINDOWS_H
#define PANEROTESTWINDOWS_H

#include "../app/ToolKit/panerorecyclebin.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QTemporaryDir>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#undef near // (names of 16-bit Windows)
#undef far

/**
 * For tests that move files to the Recycle Bin of whoever runs them (Windows has no other
 * one for a test): they look only at what was below their own temporary folder, and take it
 * out again at the end.
 */
namespace PaneroTestWindows
{
/// The "$I" records of what was below @p folder; of one @p name, or of all.
inline QStringList recycled(const QString &folder, const QString &name = QString())
{
    QStringList found;
    const QString below = QDir::cleanPath(folder) + QLatin1Char('/');
    QDirIterator it(below.left(3) + QStringLiteral("$Recycle.Bin"), {QStringLiteral("$I*")}, QDir::Files | QDir::Hidden | QDir::System,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile record(it.next());
        PaneroRecycleBin::Info info;
        if (!record.open(QIODevice::ReadOnly) || !PaneroRecycleBin::parseInfo(record.readAll(), &info))
            continue;
        const QString path = QDir::fromNativeSeparators(info.originalPath);
        if (path.startsWith(below, Qt::CaseInsensitive) && (name.isEmpty() || QFileInfo(path).fileName() == name))
            found << record.fileName();
    }
    return found;
}

/// Takes what was below @p folder out of the Recycle Bin.
inline void cleanRecycled(const QString &folder)
{
    for (const QString &record : recycled(folder)) {
        QString item = record;
        item[item.lastIndexOf(QLatin1String("/$I")) + 2] = QLatin1Char('R');
        QFileInfo(item).isDir() ? QDir(item).removeRecursively() : QFile::remove(item);
        QFile::remove(record);
    }
}

struct CleanLater {
    explicit CleanLater(const QString &path)
        : folder(path)
    {
    }
    ~CleanLater() { cleanRecycled(folder); }
    const QString folder;
};

/// Wine has no Recycle Bin as Windows has it.
inline bool hasRecycleBin()
{
    static const bool there = []() {
        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("probe.txt")));
        if (!file.open(QIODevice::WriteOnly))
            return false;
        file.close();
        const bool moved = PaneroRecycleBin::moveThere(file.fileName()) && recycled(dir.path()).size() == 1;
        cleanRecycled(dir.path());
        return moved;
    }();
    return there;
}

inline bool isWine()
{
    return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
}
}

/// At the start of a test that moves files of @p folder there
#define USES_RECYCLE_BIN(folder) \
    if (!PaneroTestWindows::hasRecycleBin()) \
        QSKIP("no Recycle Bin here (Wine)"); \
    const PaneroTestWindows::CleanLater cleanLater(folder)
#else
#define USES_RECYCLE_BIN(folder)
#endif

#endif // PANEROTESTWINDOWS_H

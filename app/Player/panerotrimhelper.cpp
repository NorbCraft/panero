/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// panero-trim: Panero Player's Trim runs its cuts here (TOOLS-SPEC §3.2,
// D-057 M2), so a damaged video cannot take Panero down. One request per
// run; the answers are lines on standard output:
//
//   panero-trim key-frames FILE MS            key-frames BEFORE AFTER DURATION
//   panero-trim cut FILE START END TARGET     progress N … then done START DURATION STREAMS [LEFT,OUT]
//                                             (TARGET flushed to the disk)
//   panero-trim inspect FILE                  done 0 DURATION STREAMS
//
// Errors: "error CODE DETAIL" (PaneroTrimCut's codes) and exit code 1.
// Times are in ms. The helper ends with Panero, also when that crashes.

#include "panerotrimcut.h"

#include <QFile>
#include <QThread>

#include <cstdio>

#ifdef Q_OS_LINUX
#include <csignal>
#include <fcntl.h>
#include <sys/prctl.h>
#include <unistd.h>
#elif defined(Q_OS_WIN)
#include <fcntl.h>
#include <io.h>
#include <qt_windows.h>
#include <tlhelp32.h>
#endif

namespace
{
void say(const QString &line)
{
    std::fputs(line.toUtf8().constData(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

int fail(const QString &code, const QString &detail = QString())
{
    QString line = QStringLiteral("error ") + code;
    if (!detail.isEmpty())
        line += QLatin1Char(' ') + QString(detail).replace(QLatin1Char('\n'), QLatin1Char(' '));
    say(line);
    return 1;
}

/// The clip on the disk before Panero puts it in place (fsync).
bool flushed(const char *path)
{
#ifdef Q_OS_LINUX
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    const bool synced = ::fsync(fd) == 0;
    ::close(fd);
    return synced;
#else
    QFile file(QFile::decodeName(path));
    return file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly) && file.flush();
#endif
}

#ifdef Q_OS_WIN
/// The process that started this one; null when it has ended already.
HANDLE parentProcess()
{
    DWORD parent = 0;
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (all == INVALID_HANDLE_VALUE)
        return nullptr;
    PROCESSENTRY32W entry = {};
    entry.dwSize = sizeof(entry);
    for (BOOL more = Process32FirstW(all, &entry); more && !parent; more = Process32NextW(all, &entry)) {
        if (entry.th32ProcessID == GetCurrentProcessId())
            parent = entry.th32ParentProcessID;
    }
    CloseHandle(all);
    const HANDLE process = parent ? OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, parent) : nullptr;
    if (!process)
        return nullptr;
    // (its number may belong to another program by now, one that is younger than this one)
    FILETIME theirs, ours, unused;
    if (GetProcessTimes(process, &theirs, &unused, &unused, &unused) && GetProcessTimes(GetCurrentProcess(), &ours, &unused, &unused, &unused)
        && CompareFileTime(&theirs, &ours) > 0) {
        CloseHandle(process);
        return nullptr;
    }
    return process;
}

void CALLBACK parentEnded(void *, BOOLEAN)
{
    TerminateProcess(GetCurrentProcess(), 1);
}
#endif

/// A cut that nobody waits for any more would go on writing.
void endWithPanero()
{
#ifdef Q_OS_LINUX
    prctl(PR_SET_PDEATHSIG, SIGKILL);
#elif defined(Q_OS_WIN)
    HANDLE wait = nullptr;
    if (const HANDLE parent = parentProcess())
        RegisterWaitForSingleObject(&wait, parent, parentEnded, nullptr, INFINITE, WT_EXECUTEONLYONCE);
#endif
}

qint64 number(const char *text, bool *ok)
{
    return QString::fromLocal8Bit(text).toLongLong(ok);
}
}

int main(int argc, char **argv)
{
    endWithPanero();
#ifdef Q_OS_WIN
    _setmode(_fileno(stdout), _O_BINARY); // (a line ends with \n there, too)
#endif
    const QString request = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    if (request == QLatin1String("key-frames") && argc == 4) {
        bool ok = false;
        const qint64 ms = number(argv[3], &ok);
        if (!ok)
            return fail(QStringLiteral("usage"));
        const PaneroTrimCut::KeyFrames frames = PaneroTrimCut::keyFramesAround(QFile::decodeName(argv[2]), ms);
        if (!frames.error.isEmpty())
            return fail(frames.error);
        say(QStringLiteral("key-frames %1 %2 %3").arg(frames.before).arg(frames.after).arg(frames.duration));
        return 0;
    }
    if (request == QLatin1String("cut") && argc == 6) {
        bool startOk = false;
        bool endOk = false;
        const qint64 start = number(argv[3], &startOk);
        const qint64 end = number(argv[4], &endOk);
        if (!startOk || !endOk || end <= start)
            return fail(QStringLiteral("usage"));
        // window tests stop a save half way: they slow the cut down (ms per step)
        const int delay = qBound(0, qEnvironmentVariableIntValue("PANERO_TRIM_TEST_DELAY"), 200);
        const PaneroTrimCut::Clip clip = PaneroTrimCut::cut(QFile::decodeName(argv[2]), start, end, QFile::decodeName(argv[5]), [delay](int percent) {
            say(QStringLiteral("progress %1").arg(percent));
            if (delay > 0)
                QThread::msleep(static_cast<unsigned long>(delay));
            return true;
        });
        if (!clip.error.isEmpty())
            return fail(clip.error, clip.detail);
        if (!flushed(argv[5]))
            return fail(QStringLiteral("write"), QStringLiteral("fsync"));
        say(QStringLiteral("done %1 %2 %3 %4").arg(clip.start).arg(clip.duration).arg(clip.streams).arg(clip.left.join(QLatin1Char(','))).trimmed());
        return 0;
    }
    if (request == QLatin1String("inspect") && argc == 3) {
        const PaneroTrimCut::Clip clip = PaneroTrimCut::inspect(QFile::decodeName(argv[2]));
        if (!clip.error.isEmpty())
            return fail(clip.error, clip.detail);
        say(QStringLiteral("done 0 %1 %2").arg(clip.duration).arg(clip.streams));
        return 0;
    }
    std::fputs("usage: panero-trim key-frames FILE MS | cut FILE START END TARGET | inspect FILE\n", stderr);
    return 2;
}

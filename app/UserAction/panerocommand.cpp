/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerocommand.h"

#include "../krservices.h"

#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QTextCodec>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

QString PaneroCommand::pathOf(const QUrl &url)
{
#ifdef Q_OS_WIN
    if (url.isLocalFile())
        return QDir::toNativeSeparators(url.toLocalFile()); // (path() is "/C:/Letters")
#endif
    return url.path();
}

QString PaneroCommand::inFolder(const QStringList &commands, const QString &folder)
{
#ifdef Q_OS_WIN
    const QString next = QStringLiteral(" & ");
    const QString line = QStringLiteral("echo --------------------------------------- & ");
#else
    const QString next = QStringLiteral(" ; "); // TODO make this separator configurable (users may want && or ||)
    const QString line = QStringLiteral("echo --------------------------------------- ; ");
#endif
    QString all;
    for (const QString &command : commands) {
        if (!all.isEmpty())
            all += next;
        // TODO: read header from config or action-properties and place it on top of each command
        if (commands.count() > 1)
            all += line;
        all += command;
    }
#ifdef Q_OS_WIN
    // cmd.exe cannot be in a shared folder: pushd gives it a drive letter for the time of the command
    const QString path = QDir::toNativeSeparators(folder);
    if (path.startsWith(QLatin1String("\\\\")))
        return QStringLiteral("(pushd %1 && (%2 & popd))").arg(KrServices::quote(path), all);
    return QLatin1String("(cd /d ") + KrServices::quote(path) + QLatin1String(" && (") + all + QLatin1String("))");
#else
    return QLatin1String("(cd ") + KrServices::quote(folder) + QLatin1String(" && (") + all + QLatin1String("))");
#endif
}

QString PaneroCommand::fromOutput(const QByteArray &output)
{
#ifdef Q_OS_WIN
    // UTF-8 (git, Python, …) when it is that; else what Windows' own programs write
    QTextCodec::ConverterState state;
    const QString text = QTextCodec::codecForName("UTF-8")->toUnicode(output.constData(), output.size(), &state);
    if (state.invalidChars == 0 && state.remainingChars == 0)
        return text;
    const int length = MultiByteToWideChar(CP_OEMCP, 0, output.constData(), output.size(), nullptr, 0);
    QString old(length, Qt::Uninitialized);
    MultiByteToWideChar(CP_OEMCP, 0, output.constData(), output.size(), reinterpret_cast<wchar_t *>(old.data()), length);
    return old;
#else
    return QString::fromLocal8Bit(output.data());
#endif
}

void PaneroCommand::stop(QProcess *shell)
{
#ifdef Q_OS_WIN
    if (shell->state() != QProcess::NotRunning) {
        QProcess::startDetached(QStringLiteral("taskkill"),
                                {QStringLiteral("/PID"), QString::number(shell->processId()), QStringLiteral("/T"), QStringLiteral("/F")});
        return;
    }
#endif
    shell->kill();
}

#ifdef Q_OS_WIN
bool PaneroCommand::startInConsole(const QString &command)
{
    QProcess console;
    const QString shell = QStandardPaths::findExecutable(QStringLiteral("cmd.exe"));
    console.setProgram(shell.isEmpty() ? QStringLiteral("cmd.exe") : shell);
    console.setNativeArguments(QLatin1String("/V:OFF /S /K \"") + command + QLatin1Char('"'));
    console.setWorkingDirectory(QDir::tempPath());
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("PERCENT_SIGN"), QStringLiteral("%")); // KShell::quoteArg() writes it for "%"
    console.setProcessEnvironment(environment);
    console.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NEW_CONSOLE;
        args->flags &= ~DWORD(DETACHED_PROCESS | CREATE_NO_WINDOW);
        args->startupInfo->dwFlags &= ~DWORD(STARTF_USESTDHANDLES);
        args->inheritHandles = false;
    });
    return console.startDetached();
}
#endif

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCOMMAND_H
#define PANEROCOMMAND_H

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QUrl>

class QProcess;

/// The commands of user actions and of the command line, for the shell of the system:
/// /bin/sh on Linux, cmd.exe on Windows.
namespace PaneroCommand
{
/// What a command gets for a file or folder: the path as the system writes it
/// ("C:\Letters\a.txt" on Windows), for other places the path there.
QString pathOf(const QUrl &url);

/// @p commands one after the other in @p folder; when the folder is not there, none runs.
/// For KProcess::setShellCommand() or startInConsole().
QString inFolder(const QStringList &commands, const QString &folder);

/// What a program wrote, as text (Windows: in the code page of its console).
QString fromOutput(const QByteArray &output);

/// Ends the shell and, on Windows, the programs it started (they would run on there).
void stop(QProcess *shell);

#ifdef Q_OS_WIN
/// Runs @p command (from inFolder()) in a console window of its own, which stays open.
bool startInConsole(const QString &command);
#endif
}

#endif

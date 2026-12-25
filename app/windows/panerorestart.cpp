/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerorestart.h"
#include "../Help/panerosettingsarchive.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>

#include <windows.h>

namespace
{
const char After[] = "PANERO_AFTER"; ///< the process to wait for
const char Import[] = "PANERO_IMPORT"; ///< the folder with an import's files
const char ListName[] = "/files.json";
}

void PaneroRestart::startNext(const QString &stageDir, const QVector<QPair<QString, QString>> &files)
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QLatin1String(After), QString::number(QCoreApplication::applicationPid()));
    if (!stageDir.isEmpty()) {
        QJsonArray list;
        for (const auto &file : files)
            list << QJsonArray{file.first, file.second};
        QFile out(stageDir + QLatin1String(ListName));
        if (out.open(QIODevice::WriteOnly))
            out.write(QJsonDocument(list).toJson());
        environment.insert(QLatin1String(Import), stageDir);
    }
    QProcess process;
    process.setProcessEnvironment(environment);
    process.setProgram(QCoreApplication::applicationFilePath());
    process.setArguments({QStringLiteral("--new-window")});
    process.startDetached();
}

void PaneroRestart::waitForTheOneBefore()
{
    const DWORD before = qEnvironmentVariable(After).toULong();
    const QString stageDir = qEnvironmentVariable(Import);
    qunsetenv(After); // not for the programs that this one starts
    qunsetenv(Import);
    if (const HANDLE process = before ? OpenProcess(SYNCHRONIZE, FALSE, before) : nullptr) {
        WaitForSingleObject(process, 60000);
        CloseHandle(process);
    }
    QFile in(stageDir + QLatin1String(ListName));
    if (stageDir.isEmpty() || !in.open(QIODevice::ReadOnly))
        return;
    QVector<QPair<QString, QString>> files;
    for (const QJsonValue &file : QJsonDocument::fromJson(in.readAll()).array())
        files << qMakePair(file.toArray().at(0).toString(), file.toArray().at(1).toString());
    PaneroSettingsArchive::putInPlace(stageDir, files);
}

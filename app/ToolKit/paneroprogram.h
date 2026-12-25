/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPROGRAM_H
#define PANEROPROGRAM_H

#include "../panerowording.h"

#include <KLocalizedString>

#include <QCoreApplication>
#include <QStandardPaths>
#include <QString>

/// The programs Panero starts for a part of its work (qpdf, 7z). On Linux a package brings
/// them; on Windows Panero's installer does, beside panero.exe and in "7-Zip".
namespace PaneroProgram
{
/// The program's path, empty when it is not there.
inline QString find(const QString &name)
{
#ifdef Q_OS_WIN
    const QString own = QCoreApplication::applicationDirPath();
    const QString brought = QStandardPaths::findExecutable(name, {own, own + QStringLiteral("/7-Zip")});
    if (!brought.isEmpty())
        return brought;
#endif
    return QStandardPaths::findExecutable(name);
}

/// "It was not found" and how to get it.
inline QString missing(const QString &name)
{
    Q_UNUSED(name)
    return PANERO_TEXT(i18n("It was not found. Install the package %1.", name), i18n("It was not found. Install Panero again to get it back."));
}
}

#endif // PANEROPROGRAM_H

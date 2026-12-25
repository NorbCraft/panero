/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROLP_H
#define PANEROLP_H

#include <KLocalizedString>

#include <QRegularExpression>
#include <QStandardPaths>
#include <QString>

/// CUPS' `lp`, which hands a finished PDF to the printer (Panero PDF, Photos). It says
/// whether the printer system took it; Qt's own printing does not (review 6-3).
namespace PaneroLp
{
/// The program, empty when it is not installed.
inline QString program()
{
    return QStandardPaths::findExecutable(QStringLiteral("lp"));
}

inline QString missing()
{
    return i18n("Printing needs the lp program of CUPS, which was not found. Install the package cups-client.");
}

/// What to say when `lp` ended with @p exitCode; @p errors is what it wrote.
inline QString refusal(int exitCode, const QString &errors)
{
    QString detail = errors.trimmed();
    const int name = detail.indexOf(QLatin1String("lp: ")); // "lp: …" or "/usr/bin/lp: …"
    if (name >= 0 && !detail.leftRef(name).contains(QLatin1Char(' ')))
        detail = detail.mid(name + 4);
    return detail.isEmpty() ? i18n("The printer did not take the pages (lp ended with code %1).", exitCode)
                            : i18n("The printer did not take the pages: %1", detail);
}
}

#endif // PANEROLP_H

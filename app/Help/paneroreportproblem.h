/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROREPORTPROBLEM_H
#define PANEROREPORTPROBLEM_H

#include <QString>

class QWidget;

/**
 * Help > Report a Problem (D-024): system information and the last lines
 * Panero printed, shown first so the user sees what would be shared. "Copy"
 * puts the text on the clipboard, "Open the Issue Page" opens the issue form
 * in the browser. Nothing is sent automatically. The home folder is written
 * as "~".
 */
namespace PaneroReportProblem
{
/// System information (Markdown list).
QString systemInformation();
/// System information and the recent log lines, ready to paste into an issue.
QString reportText();
/// The issue form on GitHub.
QString issueUrl();
void show(QWidget *parent);
}

#endif // PANEROREPORTPROBLEM_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROWHATSNEW_H
#define PANEROWHATSNEW_H

#include <QString>

class QWidget;

/**
 * What's New (D-024): the notes of app/panero-whatsnew.md, shown once after
 * an update (config Panero / "Last Version Seen") and from Help > What's New.
 * A new profile does not get them: the first-start assistant runs instead.
 */
namespace PaneroWhatsNew
{
/// The running version without build details ("0.1.1").
QString currentVersion();
/// The notes file (resource).
QString notes();
/// Help > What's New: every section.
void showAll(QWidget *parent);
/**
 * After the main window was created: remember the version on a new profile
 * (or when told to skip, e.g. right after a settings import), otherwise show
 * the sections newer than the last version seen, once.
 */
void checkAfterStart(QWidget *mainWindow, bool newProfile, bool skip);
}

#endif // PANEROWHATSNEW_H

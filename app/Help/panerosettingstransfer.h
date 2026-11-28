/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSETTINGSTRANSFER_H
#define PANEROSETTINGSTRANSFER_H

#include <QString>

class QWidget;

/**
 * Settings > Export Settings / Import Settings (D-024), see
 * PaneroSettingsArchive for the file layout.
 *
 * An import is applied after Panero has quit (Panero saves its settings on
 * quit and would overwrite imported ones): the checked files are staged, a
 * small shell step waits for this process to end, keeps each current file as
 * "<name>.before-import", copies the staged files into place and starts
 * Panero again. Linux only (Windows: export only).
 */
namespace PaneroSettingsTransfer
{
void exportSettings(QWidget *parent);
void importSettings(QWidget *parent);
/// True where an import can be applied (the restart step needs /bin/sh).
bool importSupported();
/// Folder of the staged files of an import.
QString stageDir();
/**
 * At start: if the restart step applied an import, tell the result (not
 * modal) and remove the staged files. Returns true when an import was applied.
 */
bool reportImportResult(QWidget *mainWindow);
}

#endif // PANEROSETTINGSTRANSFER_H

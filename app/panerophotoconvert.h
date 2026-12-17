/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPHOTOCONVERT_H
#define PANEROPHOTOCONVERT_H

#include "ImageViewer/paneroconvert.h"

#include <QStringList>

class QWidget;

/**
 * Convert & Resize (PH-3, TOOLS-SPEC §4.2), the work: new files for the
 * photos in @p folder (made when it is not there), never changing the
 * originals. The names are planned first (Multi-Rename's pattern; the date
 * taken read when the pattern has it; the same name twice gets "-2"), then
 * two workers write the photos through Photos' safe save (decoded, resized,
 * encoded, the metadata kept without the location when asked, read back,
 * then renamed into place; a file already there is never replaced). Activity
 * shows it with Stop; one Undo moves the new files to the Trash (and removes
 * the folder when Panero made it and nothing else is in it). Local folders
 * only, as rotating from the panel. It lives in the program, so it goes on
 * when Photos closes.
 */
namespace PaneroPhotoConvert
{
void start(QWidget *window, const QStringList &paths, const PaneroConvert::Settings &settings, const QString &folder);
}

#endif // PANEROPHOTOCONVERT_H

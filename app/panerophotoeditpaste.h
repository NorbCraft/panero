/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPHOTOEDITPASTE_H
#define PANEROPHOTOEDITPASTE_H

#include "ImageViewer/paneroimagesaver.h"

#include <QSize>
#include <QStringList>

class QWidget;

/**
 * Paste Edit to Marked Photos (PH-9, TOOLS-SPEC §4.3): the last edit saved in
 * Photos onto the marked photos. Asked once, with Panero's pop-up:
 *  - Save Copies: "NAME-edited.jpg" next to each photo (its own format where
 *    Panero writes it, else JPEG); the photos stay as they are.
 *  - Replace Originals: each original is copied to the Trash first and then
 *    replaced in one rename (the safe writer); RAW photos keep the edit in
 *    their .xmp sidecar, as Edit's Save Edit. Photos that cannot be replaced
 *    (HEIC, read-only folders) are left as they are and listed.
 * One photo after another on a worker, in Activity (cancellable), and one Undo:
 * the copies go to the Trash, the originals come back, the sidecars are as
 * they were. Local folders only, as rotating from the panel. It lives in the
 * program, so it goes on when Photos closes.
 */
namespace PaneroPhotoEditPaste
{
/// Asks in @p window, then pastes @p recipe (made on a photo of @p recipeSize
/// named @p fromName, saved with @p saved's quality and metadata choices)
/// onto @p paths.
void start(QWidget *window, const QStringList &paths, const PaneroEditRecipe &recipe, const QSize &recipeSize,
           const QString &fromName, const PaneroImageSave::Options &saved);
}

#endif // PANEROPHOTOEDITPASTE_H

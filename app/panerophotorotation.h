/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPHOTOROTATION_H
#define PANEROPHOTOROTATION_H

#include <QStringList>

class QWidget;

/**
 * Rotate Left / Right from the file manager (FM-1): the chosen photos are
 * turned in place on a worker, without quality loss, as in Photos
 * (PaneroImageRotate); one Undo turns them all back. Photos that cannot be
 * turned that way (HEIC, RAW, read-only, network and cloud folders …) are
 * left unchanged and named afterwards, with the hint to rotate them in
 * Photos' Edit.
 */
namespace PaneroPhotoRotation
{
/// @p quarterTurns: 1 clockwise (Rotate Right), -1 counter-clockwise.
void rotate(const QStringList &paths, int quarterTurns, QWidget *parent);
}

#endif // PANEROPHOTOROTATION_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROAPNG_H
#define PANEROAPNG_H

class QString;
class QSize;
struct PaneroImageFrame;

/// Read a bounded animation from a PNG. Qt 5 decodes each reconstructed frame.
void loadPaneroApng(const QString &path, const QSize &bounds, PaneroImageFrame &frame);

#endif // PANEROAPNG_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGEFILE_H
#define PANEROIMAGEFILE_H

#include <QImageReader>
#include <QString>

/// Before a photo is read: Windows calls a BMP ".dib" too, but to Qt that ending means a
/// bitmap without a file header, so the content decides there.
inline void paneroPrepareReader(QImageReader &reader, const QString &path)
{
    if (path.endsWith(QLatin1String(".dib"), Qt::CaseInsensitive))
        reader.setDecideFormatFromContent(true);
}

#endif // PANEROIMAGEFILE_H

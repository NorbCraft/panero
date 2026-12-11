/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPHOTOSTRIP_H
#define PANEROPHOTOSTRIP_H

#include "panerostrip.h"

/**
 * The photos of Photos' strip (D-023): thumbnails from the shared cache, or
 * read in the thread pool and stored there. A cloud photo is read only when
 * it is already completely downloaded (D-047).
 */
class PaneroPhotoStripProvider : public PaneroStripProvider
{
public:
    void requestThumbnail(const QString &path, QObject *context, const std::function<void(const QImage &)> &done) override;
    QIcon placeholder(const QString &path) const override;
    QString toolTip(const QString &path) const override;
};

#endif // PANEROPHOTOSTRIP_H

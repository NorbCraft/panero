/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPHOTOSTRIP_H
#define PANEROPHOTOSTRIP_H

#include "panerostrip.h"

#include <QDateTime>
#include <QHash>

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
    /// The thumbnail was read from a file of another date than @p modified.
    bool isOutdated(const QString &path, const QDateTime &modified) const;

private:
    QHash<QString, QDateTime> m_dates; ///< of the files the thumbnails were read from
    /// A video (PH-1): a frame and its length; with @p readable false, none.
    static void requestVideoThumbnail(const QString &path, QObject *context, const std::function<void(const QImage &)> &done, bool readable);
};

#endif // PANEROPHOTOSTRIP_H

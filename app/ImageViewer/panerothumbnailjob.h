/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTHUMBNAILJOB_H
#define PANEROTHUMBNAILJOB_H

#include <QFutureWatcher>
#include <QImage>
#include <QObject>
#include <QString>
#include <QVector>

class PaneroMediaProvider;
class PaneroPageRenderer;

/**
 * Small pictures of files, made by Panero's own tools: photos (also RAW and HEIC) by
 * Photos, videos and the covers of music by the Player, the first page of a PDF by
 * Panero PDF. The panels use it on Windows, where KDE's thumbnail programs
 * (KIO::PreviewJob, kio-extras) do not exist. Pictures of at most
 * PaneroThumbnailCache::Size are kept in that cache.
 */
class PaneroThumbnailJob : public QObject
{
    Q_OBJECT

public:
    struct File {
        QString path; ///< local; an empty one has no picture
        QString mime;
    };
    /// The tools' engines; without one (null) its files have no picture.
    struct Engines {
        const PaneroMediaProvider *media;
        const PaneroPageRenderer *pages;
    };

    /// Which engines @p files need: the caller loads only those (GUI thread).
    static bool needsMedia(const QVector<File> &files);
    static bool needsPages(const QVector<File> &files);

    /// Starts at once. The pictures fit into @p size logical pixels on a screen with @p ratio.
    PaneroThumbnailJob(const QVector<File> &files, int size, qreal ratio, const Engines &engines, QObject *parent);
    /// Nothing is told any more; a picture that is being made ends unheard.
    ~PaneroThumbnailJob() override;

Q_SIGNALS:
    /// For each file once, in any order; @p image is null when it has no picture.
    void made(int index, const QImage &image);
    void finished();

private:
    QFutureWatcher<QImage> m_watcher;
};

#endif // PANEROTHUMBNAILJOB_H

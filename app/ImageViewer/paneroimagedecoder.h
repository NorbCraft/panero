/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGEDECODER_H
#define PANEROIMAGEDECODER_H

#include <QFutureWatcher>
#include <QDateTime>
#include <QImage>
#include <QObject>
#include <QVector>

struct PaneroImageFrame {
    enum class Status { Ready, NeedsExplicitLoad, TooLarge, Error, Gone };

    Status status = Status::Error;
    QImage image;
    QSize originalSize;
    QString error;
    QVector<QPair<QImage, int>> animation;
    int loops = 0;
    QString animationNote; ///< why it shows only its first picture
    int pageCount = 1;
    bool canEdit = false;
    qint64 sourceBytes = -1;
    QDateTime sourceModified;
};

/**
 * Decodes the current image first, then at most its two neighbours, without
 * reading files on the GUI thread. Replacing the selection discards queued
 * work. A decode already running is kept when its image is still wanted
 * (for example the prefetched neighbour the user moves to) and dropped
 * otherwise.
 *
 * Memory: the decoded image may use at most decodeBudget() bytes. Previews
 * of larger photos still open when the codec can decode at a reduced size
 * (JPEG); a full-resolution request then gets the largest size that fits.
 */
class PaneroImageDecoder : public QObject
{
    Q_OBJECT

public:
    explicit PaneroImageDecoder(QObject *parent = nullptr);
    static bool supportsPath(const QString &path);
    /// @p path was changed: what was read of it, or is being read, is out of date.
    void forget(const QString &path);

    /// Size of the preview frame decoded for @p bounds (device pixels):
    /// fitted inside the bounds and capped, never enlarged.
    static QSize previewSize(const QSize &originalSize, const QSize &bounds);

    /// Largest decoded image in bytes; tests may lower it.
    static qint64 decodeBudget();
    static void setDecodeBudget(qint64 bytes);

    /// Number of decodes started by decode() in this process (tests, benchmarks).
    static int decodeCount();

    /// Empty bounds request the original resolution and disable prefetch.
    void show(const QString &path, const QSize &bounds,
              const QString &next = QString(), const QString &previous = QString(), bool allowSlowRead = false, int page = 0);

    /// Derives the display frame from a local file. Call from a worker.
    static PaneroImageFrame decode(const QString &path, const QSize &bounds, bool allowSlowRead = false,
                                   int page = 0, bool playAnimation = false, bool preserveProfile = false);

Q_SIGNALS:
    void frameReady(const QString &path, const PaneroImageFrame &frame);
    /// A neighbour fetched ahead is decoded (the strip uses it for cloud photos, D-047).
    void neighbourReady(const QString &path, const PaneroImageFrame &frame);

private:
    struct Request {
        QString path;
        QSize bounds;
        bool allowSlowRead;
        int page;
        bool operator==(const Request &other) const;
    };

    struct CachedFrame {
        Request request;
        PaneroImageFrame frame;
    };

    void startNext();
    void dropCached(const QString &path);
    void cacheFrame(const Request &request, const PaneroImageFrame &frame);
    /// True when @p done delivers the image @p wanted asks for.
    static bool covers(const Request &done, const Request &wanted);

    QFutureWatcher<PaneroImageFrame> m_watcher;
    QVector<Request> m_visible;
    QVector<Request> m_pending;
    QVector<CachedFrame> m_cache;
    Request m_active{};
    bool m_running = false;
    bool m_stale = false; ///< the running decode reads a file that was changed meanwhile
};

#endif // PANEROIMAGEDECODER_H

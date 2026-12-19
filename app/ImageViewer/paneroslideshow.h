/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSLIDESHOW_H
#define PANEROSLIDESHOW_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>

/**
 * Photos' slideshow (PH-6, TOOLS-SPEC §4.3): the timer, the order (as
 * shown, or shuffled with the photo shown first), how long a video plays
 * (to its end, or its first 10 s; §3.3) and keeping the display
 * awake while it runs (the desktop portal's Inhibit, else
 * org.freedesktop.ScreenSaver; nothing on other systems). The viewer moves
 * to the photo on advance() and draws the controls.
 */
class PaneroSlideshow : public QObject
{
    Q_OBJECT
public:
    explicit PaneroSlideshow(QObject *parent = nullptr);
    ~PaneroSlideshow() override;

    /// Starts with @p current over @p photos (in the order shown).
    void start(const QStringList &photos, const QString &current);
    void stop();
    bool isRunning() const { return m_running; }
    bool isPaused() const { return m_paused; }
    void setPaused(bool paused);
    /// 3, 5 or 10 seconds.
    int interval() const { return m_interval; }
    void setInterval(int seconds);
    bool isShuffled() const { return m_shuffled; }
    /// A new order; the photo @p current stays where the show is.
    void setShuffled(bool shuffled, const QString &current);
    /// The photo @p direction steps (±1) from @p current in the show's order,
    /// round to the start again; photos no longer in @p available (moved to
    /// the Trash meanwhile) are passed over. Empty when none is left.
    QString step(const QString &current, int direction, const QStringList &available) const;
    int count() const { return m_order.size(); }
    /// The time to the next photo starts again (after ← or →).
    void restartTimer();

    /// How long a video stays in the show (TOOLS-SPEC §3.3): it plays to its end,
    /// or its first 10 seconds.
    enum class VideoLength { Whole, First10 };
    VideoLength videoLength() const { return m_videoLength; }
    void setVideoLength(VideoLength length);
    /// The show is on a video (true) or a photo: a video holds the show until it
    /// ends (videoEnded()), or for its first 10 seconds.
    void setOnVideo(bool video);
    bool isOnVideo() const { return m_onVideo; }
    /// The video shown played to its end: the next photo now.
    void videoEnded();

    static const QVector<int> &intervals();

Q_SIGNALS:
    /// Time for the next photo.
    void advance();
    /// Running, paused, interval or order changed.
    void changed();

private:
    void makeOrder(const QString &current);
    /// the timer for what is shown: the interval, a video's 10 s, or none (to its end)
    void startTimer();
    void keepAwake(bool awake);
    void release(const QString &portalRequest, uint cookie);

    QTimer m_timer;
    QStringList m_photos; ///< in the order shown
    QStringList m_order; ///< the show's order
    bool m_running = false;
    bool m_paused = false;
    bool m_shuffled = false;
    int m_interval = 5;
    VideoLength m_videoLength = VideoLength::Whole;
    bool m_onVideo = false;
    QString m_portalRequest; ///< the portal's inhibition, closed to end it
    uint m_cookie = 0; ///< org.freedesktop.ScreenSaver's inhibition
    int m_awakeGeneration = 0; ///< an answer arriving after stop() is released at once
};

#endif // PANEROSLIDESHOW_H

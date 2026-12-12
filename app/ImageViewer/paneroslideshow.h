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
 * shown, or shuffled with the photo shown first) and keeping the display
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

    static const QVector<int> &intervals();

Q_SIGNALS:
    /// Time for the next photo.
    void advance();
    /// Running, paused, interval or order changed.
    void changed();

private:
    void makeOrder(const QString &current);
    void keepAwake(bool awake);
    void release(const QString &portalRequest, uint cookie);

    QTimer m_timer;
    QStringList m_photos; ///< in the order shown
    QStringList m_order; ///< the show's order
    bool m_running = false;
    bool m_paused = false;
    bool m_shuffled = false;
    int m_interval = 5;
    QString m_portalRequest; ///< the portal's inhibition, closed to end it
    uint m_cookie = 0; ///< org.freedesktop.ScreenSaver's inhibition
    int m_awakeGeneration = 0; ///< an answer arriving after stop() is released at once
};

#endif // PANEROSLIDESHOW_H

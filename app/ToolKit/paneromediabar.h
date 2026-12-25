/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMEDIABAR_H
#define PANEROMEDIABAR_H

#include <QWidget>

class QAction;
class QHBoxLayout;
class QLabel;
class QToolButton;

/**
 * A seek bar (tool kit, TOOLS-SPEC §3.1): the played part in the accent
 * colour and a handle. Dragging seeks to key frames while the mouse moves
 * and to the exact frame on release; hovering reports the time under the
 * mouse (the Player shows a preview there).
 */
class PaneroSeekBar : public QWidget
{
    Q_OBJECT

public:
    explicit PaneroSeekBar(QWidget *parent = nullptr);
    void setDuration(qint64 ms);
    /// Ignored while the user drags.
    void setPosition(qint64 ms);
    qint64 duration() const
    {
        return m_duration;
    }
    qint64 position() const
    {
        return m_position;
    }
    bool isDragging() const
    {
        return m_dragging;
    }
    /// The time under the mouse as a tooltip (on by default; the Player shows previews instead).
    void setTimeTips(bool on)
    {
        m_timeTips = on;
    }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

Q_SIGNALS:
    /// @p exact on release; while dragging, at most every 80 ms.
    void seekRequested(qint64 ms, bool exact);
    /// The time under the mouse and the point above it (global).
    void hovered(qint64 ms, const QPoint &anchor);
    void hoverEnded();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QRectF track() const;
    qint64 timeAt(int x) const;
    qint64 m_duration = 0;
    qint64 m_position = 0;
    qint64 m_hover = -1;
    bool m_dragging = false;
    bool m_timeTips = true;
    qint64 m_lastDragSeek = 0;
};

/**
 * The controls of a playing video or audio file (tool kit, TOOLS-SPEC §3.1,
 * §3.3, §3.4): play/pause, the time, the seek bar, the length, mute and
 * "Open in Player". The same bar in Quick View, in Photos and, with more
 * buttons, in the Player. It shows a state and asks for changes; the owner
 * plays the file.
 */
class PaneroMediaBar : public QWidget
{
    Q_OBJECT

public:
    explicit PaneroMediaBar(QWidget *parent = nullptr);

    /// The state to show; @p duration 0 while unknown.
    void setState(qint64 position, qint64 duration, bool paused, bool muted);
    /// The mute button's icon follows the volume (0–130 %).
    void setVolume(int volume);
    void setOpenInPlayerVisible(bool visible);
    /// The Player's own buttons: before play/pause (previous), right after it
    /// (next), and after mute (subtitles, full screen, more).
    void addLeading(QWidget *widget);
    void addAfterPlay(QWidget *widget);
    void addTrailing(QWidget *widget);
    PaneroSeekBar *seekBar() const
    {
        return m_seek;
    }
    QToolButton *playButton() const
    {
        return m_play;
    }
    QToolButton *muteButton() const
    {
        return m_mute;
    }
    QToolButton *openInPlayerButton() const
    {
        return m_open;
    }

    /// "4:05", or "1:02:03" when @p reference (the length) is an hour or more.
    static QString timeText(qint64 ms, qint64 reference = 0);
    /// A video's length on its thumbnail (the strips): a small dark label at the bottom right.
    static void paintDurationBadge(QImage &thumbnail, qint64 ms);
    /// A strip cell's thumbnail, @p side logical pixels square at @p ratio: the
    /// middle of @p frame, with the length when @p duration > 0 (Photos, the Player).
    static QImage squareThumbnail(const QImage &frame, qint64 duration, int side, qreal ratio);

Q_SIGNALS:
    void pauseRequested(bool paused);
    void seekRequested(qint64 ms, bool exact);
    void muteRequested(bool muted);
    /// The mouse wheel over the mute button: +5 or −5.
    void volumeStepRequested(int step);
    void openInPlayerRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    /// The wheel changes the volume where it is asked for (the Player; not Quick View or Photos).
    bool volumeScrolls() const;
    void updateTimes();
    QHBoxLayout *m_row;
    int m_leadingCount = 0;
    QAction *m_playAction;
    QAction *m_muteAction;
    QAction *m_openAction;
    QToolButton *m_play;
    QToolButton *m_mute;
    QToolButton *m_open;
    QLabel *m_time;
    QLabel *m_length;
    PaneroSeekBar *m_seek;
    bool m_paused = true;
    bool m_muted = false;
    int m_volume = 100;
};

#endif // PANEROMEDIABAR_H

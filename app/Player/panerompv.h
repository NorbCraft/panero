/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMPV_H
#define PANEROMPV_H

#include "../Tools/paneromediaview.h"

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QSize>
#include <QStringList>
#include <QTimer>

#include <atomic>

struct mpv_handle;
struct mpv_event;
struct mpv_event_end_file;

/**
 * One libmpv player (Panero Player, Phase 27, TOOLS-SPEC §3.1): the files it
 * plays, its state and its commands. It draws nothing itself: a surface
 * (paneromediasurface.h) gives it a picture, with OpenGL or in memory.
 * libmpv's own configuration, scripts, key bindings and on-screen controls
 * are off, and only local files are played (no network, no youtube-dl).
 * Events arrive on mpv's threads and are handled on the GUI thread.
 */
class PaneroMpv : public QObject
{
    Q_OBJECT

public:
    struct Track {
        int id = 0;
        QString type; ///< "video", "audio", "sub"
        QString title;
        QString language;
        QString codec;
        bool external = false; ///< a file next to the video (subtitles)
        bool selected = false;
        bool picture = false; ///< an audio file's cover
        int width = 0; ///< video
        int height = 0;
        double fps = 0;
        int channels = 0; ///< audio
        int sampleRate = 0;
    };
    struct Chapter {
        QString title;
        qint64 start = 0; ///< ms
    };

    explicit PaneroMpv(QObject *parent = nullptr);
    ~PaneroMpv() override;

    /// Ends libmpv and its threads now (the surfaces free their render contexts
    /// first, on ending()); the player stays, invalid. Called when the program
    /// quits: windows still open then are never deleted, and libmpv's threads
    /// must not draw while the program's memory is torn down.
    void end();

    bool isValid() const
    {
        return m_handle;
    }
    mpv_handle *handle() const
    {
        return m_handle;
    }

    /// A surface draws the picture: files wait until it is ready (libmpv
    /// cannot show a video before it has somewhere to draw).
    void setSurfaceReady(bool ready);
    /// Plays @p path from @p start ms (the playlist becomes this file).
    void load(const QString &path, qint64 start, bool play);
    /// The file after the current one (gapless audio, D-057 M3): libmpv
    /// reads it ahead and moves on without a gap; fileChanged() follows.
    void setNext(const QString &path);
    void stop();
    void setPaused(bool paused);
    /// To @p ms; @p exact: the frame at that time, else the key frame before (faster).
    void seek(qint64 ms, bool exact);
    void seekBy(qint64 ms);
    /// One frame on (@p forward) or back; pauses.
    void frameStep(bool forward);
    void setMuted(bool muted);
    /// 0–130 %.
    void setVolume(int volume);
    void setSpeed(double speed);
    /// @p type "audio" or "sub"; @p id 0 = off.
    void setTrack(const QString &type, int id);
    /// Subtitles' text size, 1.0 = libmpv's normal.
    void setSubtitleScale(double scale);
    /// Where subtitles sit: 100 = libmpv's place at the bottom, less = higher (% of the height).
    void setSubtitlePosition(int percent);
    void setRepeat(bool repeat);

    /// The current frame at the video's own size, without subtitles; null without a video.
    QImage currentFrame() const;
    /// @p size pixels of libmpv's "bgr0" (or "0rgb" on big-endian machines) at @p data
    /// as an opaque Format_RGB32 image: libmpv leaves the padding byte undefined,
    /// and Qt reads it as alpha. A window with an alpha channel (every Wayland
    /// window with GNOME's title bar) showed such frames transparent, black or
    /// torn (found on 2026-12-19).
    static QImage opaqueFrame(const uchar *data, const QSize &size, qsizetype stride);
    /// libmpv's name for the bytes of QImage::Format_RGB32 on this machine.
    static const char *frameFormat();

    // the state, on the GUI thread
    PaneroMediaView::State state() const;
    QString path() const
    {
        return m_path;
    }
    QString title() const
    {
        return m_title;
    }
    int volume() const
    {
        return m_volume;
    }
    double speed() const
    {
        return m_speed;
    }
    /// The picture's size as shown (turned as the file says).
    QSize videoSize() const
    {
        return turnedSideways() ? m_videoSize.transposed() : m_videoSize;
    }
    /// The turn the file asks for (a phone held upright): 0, 90, 180 or 270 degrees clockwise.
    int pictureTurn() const
    {
        return m_pictureTurn;
    }
    /// libmpv 0.37 cannot turn a picture it draws in memory (it aborts on a turned
    /// phone video): a surface that draws in memory turns the picture itself and
    /// switches libmpv's turning off here; videoSize() and currentFrame() stay turned.
    void setSurfaceTurnsPicture(bool turns);
    QList<Track> tracks() const
    {
        return m_tracks;
    }
    QList<Chapter> chapters() const
    {
        return m_chapters;
    }
    /// A surface showed a new frame (any thread): counted for the playback
    /// statistics that PANERO_PLAYER_STATS=1 traces every two seconds.
    void frameShown()
    {
        ++m_framesShown;
    }

    /// How often a playing position is reported, in ms (Quick View: 100).
    void setPositionInterval(int ms)
    {
        m_positionInterval = ms;
    }

Q_SIGNALS:
    /// Anything in state() changed (the position at most every positionInterval).
    void changed();
    void tracksChanged();
    /// libmpv started @p path: after load(), or moving on to the next file.
    void fileChanged(const QString &path);
    /// The first picture (or sound) of the file is out, @p ms after load().
    void started(qint64 ms);
    /// Played to the end (the player keeps the last frame, paused).
    void ended();
    /// The file cannot be played; @p reason is libmpv's.
    void failed(const QString &path, const QString &reason);
    /// libmpv ends (end()): a surface frees its render context now.
    void ending();

private:
    Q_INVOKABLE void drain();
    void handle(mpv_event *event);
    QString text(const char *name) const;
    /// The file that could not be played; empty when libmpv does not say it.
    QString pathOf(const mpv_event_end_file *end) const;
    void command(const QStringList &arguments);
    void setFlag(const char *name, bool value);
    void setDouble(const char *name, double value);
    void startPending();
    void emitChanged(bool positionOnly);
    void traceStats(const char *when);
    static void wakeup(void *context);

    mpv_handle *m_handle = nullptr;
    std::atomic<bool> m_wakePending{false};
    bool m_surfaceReady = false;
    QString m_pending; ///< waits for the surface
    qint64 m_pendingStart = 0;
    bool m_pendingPlay = true;

    QString m_path;
    QString m_title;
    qint64 m_position = 0;
    qint64 m_duration = 0;
    bool m_loaded = false;
    bool m_paused = true;
    bool m_muted = false;
    bool m_ended = false;
    bool m_startReported = false;
    bool m_stepping = false; ///< a frame step forward: mpv plays one frame, then pauses
    int m_volume = 100;
    double m_speed = 1.0;
    QSize m_videoSize; ///< as libmpv reports it: not turned when the surface turns the picture
    int m_pictureTurn = 0;
    bool m_surfaceTurns = false;
    bool turnedSideways() const
    {
        return m_surfaceTurns && (m_pictureTurn == 90 || m_pictureTurn == 270);
    }
    QString m_error;
    QList<Track> m_tracks;
    QList<Chapter> m_chapters;
    QElapsedTimer m_loadTimer;

    int m_positionInterval = 100;
    QElapsedTimer m_lastPosition;
    QTimer m_positionTimer;
    std::atomic<int> m_framesShown{0};
    QTimer m_statsTimer; ///< PANERO_PLAYER_STATS=1
};

#endif // PANEROMPV_H

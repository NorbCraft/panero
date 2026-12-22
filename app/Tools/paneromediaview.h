/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMEDIAVIEW_H
#define PANEROMEDIAVIEW_H

#include <QImage>
#include <QSize>
#include <QString>

#include <functional>

class QWidget;

/**
 * Video and audio for the program (TOOLS-SPEC §3.3, §3.4), offered by Panero
 * Player's plugin (PaneroToolPlugin::mediaProvider()), so the program itself
 * links neither libmpv nor FFmpeg: Quick View and Photos play media in a view
 * the plugin makes, and the strips ask it for durations and first frames.
 *
 * No QObject crosses the plugin's boundary: the view reports changes through
 * a callback, so the program and the plugin need no shared meta-objects.
 */
class PaneroMediaView
{
public:
    struct State {
        qint64 position = 0; ///< ms
        qint64 duration = 0; ///< ms; 0 while unknown
        bool loaded = false; ///< a file is open and its duration known
        bool paused = true;
        bool muted = false;
        bool video = false; ///< a picture is shown (a video, or an audio file's cover)
        bool ended = false; ///< played to the end
        QString error; ///< the file cannot be played
    };

    virtual ~PaneroMediaView() = default;
    /// The view's widget; deleting it deletes the view.
    virtual QWidget *widget() = 0;
    /// Opens @p path at @p start ms, playing at once when @p play.
    virtual void open(const QString &path, qint64 start, bool play) = 0;
    /// Stops and forgets the file.
    virtual void close() = 0;
    virtual void setPaused(bool paused) = 0;
    /// To @p position ms: @p exact to that frame (a step, a released seek bar),
    /// else to the nearest key frame (dragging the seek bar while playing).
    virtual void seek(qint64 position, bool exact) = 0;
    virtual void setMuted(bool muted) = 0;
    virtual State state() const = 0;
    /// Called on the GUI thread when the state changes (the position about
    /// ten times a second while playing).
    virtual void setListener(const std::function<void()> &changed) = 0;
};

class PaneroMediaProvider
{
public:
    /// What a media file is, read without playing it.
    struct Probe {
        qint64 duration = -1; ///< ms; -1 unknown
        bool video = false; ///< has a picture stream (not only a cover)
        QSize size; ///< the video's size as shown (turned as the file says: a phone held upright)
        QImage frame; ///< a frame of a video (turned), or an audio file's cover (with frameSide)
        QString title;
        QString artist;
        QString album;
        QString error; ///< empty, or why the file cannot be read
    };

    virtual ~PaneroMediaProvider() = default;
    /// A new view (GUI thread).
    virtual PaneroMediaView *createView(QWidget *parent) const = 0;
    /// Thread-safe. With @p frameSide > 0 also a frame (or the cover) whose
    /// longer side is at most @p frameSide pixels.
    virtual Probe probe(const QString &path, int frameSide) const = 0;
};

#endif // PANEROMEDIAVIEW_H

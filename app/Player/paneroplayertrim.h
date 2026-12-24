/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPLAYERTRIM_H
#define PANEROPLAYERTRIM_H

#include <QImage>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QVector>
#include <QWidget>

class PaneroHeaderButton;
class PaneroModeBar;
class PaneroMpv;
class PaneroToolHost;
class QAction;
class QToolButton;
class QLabel;
class QMainWindow;

class QTemporaryFile;

/**
 * Trim's timeline (TOOLS-SPEC §3.2, the round 2 mockup "trim"): frames of
 * the video side by side, the part that is kept between two handles in the
 * accent colour, the rest dimmed, and the play head. Dragging a handle moves
 * it; a click or a drag elsewhere moves the play head. The frames are key
 * frames read on a worker (PaneroMediaProbe::frameAt).
 */
class PaneroTrimTimeline : public QWidget
{
    Q_OBJECT

public:
    explicit PaneroTrimTimeline(QWidget *parent = nullptr);

    void setVideo(const QString &path, qint64 duration);
    void setRange(qint64 start, qint64 end);
    qint64 start() const
    {
        return m_start;
    }
    qint64 end() const
    {
        return m_end;
    }
    void setPosition(qint64 ms);
    /// The handles' and the frames' places, in global coordinates (window tests).
    QPoint handleCentre(bool start) const;
    QRect stripOnScreen() const;
    /// The shortest part that can be kept, in ms.
    static qint64 shortest()
    {
        return 300;
    }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

Q_SIGNALS:
    /// A handle is being dragged (@p released: let go) to @p ms.
    void handleMoved(bool start, qint64 ms, bool released);
    void seekRequested(qint64 ms, bool exact);
    void framesShown(int count);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    enum class Drag { None, Start, End, Head };

    QRectF strip() const;
    double xOf(qint64 ms) const;
    qint64 msAt(double x) const;
    Drag handleAt(const QPointF &point) const;
    void requestFrames();

    QString m_path;
    qint64 m_duration = 0;
    qint64 m_start = 0;
    qint64 m_end = 0;
    qint64 m_position = 0;
    Drag m_drag = Drag::None;
    QVector<QImage> m_frames;
    int m_generation = 0;
    int m_waiting = 0;
    QTimer m_relayout; ///< the frames are read again a moment after the width changes
};

/**
 * Trim, a mode of Panero Player (MED-3, TOOLS-SPEC §3.2, D-057 M2): the
 * header becomes the mode's bar (Play Selection; what is kept; Cancel and
 * Save Clip…), the strip becomes the timeline. The start snaps to the
 * nearest key frame when its handle is let go, and the bar says so.
 * Save Clip… asks where with the Save popup and writes a copy without
 * re-encoding in the helper program panero-trim (Activity with Stop); the
 * new file is checked before it is put in place, and the original is never
 * replaced unless that is chosen in the popup (it then goes to the Trash).
 */
class PaneroTrimMode : public QObject
{
    Q_OBJECT

public:
    PaneroTrimMode(QMainWindow *window, PaneroMpv *player, PaneroToolHost *host);
    ~PaneroTrimMode() override;

    /// The timeline, for the window to place where its strip is.
    PaneroTrimTimeline *timeline() const
    {
        return m_timeline;
    }
    void begin(const QString &path, qint64 duration);
    void end();
    bool isActive() const
    {
        return m_active;
    }
    /// A clip is being written.
    bool isSaving() const
    {
        return m_cut != nullptr || m_placing;
    }
    /// The clip is complete and goes to its place: that cannot be stopped any more.
    bool isPlacing() const
    {
        return m_placing;
    }

    /// Space: plays the selection, or pauses.
    void togglePlay();
    /// I and O: the start or the end where the play head is.
    void setHandleHere(bool start);
    /// Home and End: the play head to a handle.
    void goToHandle(bool start);
    /// Esc: stops a save, else leaves.
    void escape();

    /// The panero-trim program: next to Panero's (a build), else Panero's libexec folder.
    static QString helperProgram();

Q_SIGNALS:
    void leaveRequested();
    /// A clip was written to @p path.
    void saved(const QString &path, const QString &message);
    /// isSaving() has ended, in whatever way.
    void savingEnded();

private:
    void build();
    void playerChanged();
    void handleMoved(bool start, qint64 ms, bool released);
    void snapStart(qint64 wanted);
    void updateLabel();
    void playSelection();
    void save();
    void writeClip(const QString &target, bool keepExisting);
    void cutFinished(int exitCode);
    void placeClip();
    void stopSaving();
    void finishSaving(const QString &error);
    void setBusy(bool busy);
    void trace(const QString &text) const;

    QMainWindow *m_window;
    PaneroMpv *m_player;
    PaneroToolHost *m_host;
    PaneroModeBar *m_bar = nullptr;
    PaneroTrimTimeline *m_timeline = nullptr;
    QLabel *m_keep = nullptr;
    QAction *m_play = nullptr;
    QAction *m_cancel = nullptr;
    QAction *m_save = nullptr;
    PaneroHeaderButton *m_saveButton = nullptr;
    QToolButton *m_playButton = nullptr;
    QToolButton *m_cancelButton = nullptr;
    QList<QAction *> m_keys;

    bool m_active = false;
    QString m_path;
    qint64 m_duration = 0;
    qint64 m_wanted = -1; ///< the start the user chose, before snapping
    bool m_snapped = false;
    QPointer<QProcess> m_keyLookup;
    int m_lookup = 0;
    bool m_playing = false; ///< playing the selection: it pauses at the end handle

    // saving
    QPointer<QProcess> m_cut;
    QString m_staged;
    QString m_target;
    bool m_keepExisting = false;
    QStringList m_replaced; ///< the file of the same name the user agreed to replace
    bool m_stopped = false;
    bool m_placing = false;
    qint64 m_length = 0; ///< of the clip that was written
    QString m_cutDone; ///< the helper's "done …" line
    QString m_cutError;
    QByteArray m_pending; ///< a line not yet complete
};

#endif // PANEROPLAYERTRIM_H

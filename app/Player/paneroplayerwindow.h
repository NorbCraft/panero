/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPLAYERWINDOW_H
#define PANEROPLAYERWINDOW_H

#include "paneromediaplaylist.h"
#include "paneroresumestore.h"
#include "panerosavepopup.h"

#include <QHash>
#include <QImage>
#include <QMainWindow>
#include <QPointer>
#include <QTimer>

class PaneroFloatingPanel;
class PaneroFullScreen;
class PaneroInhibit;
class PaneroMediaBar;
class PaneroMpv;
class PaneroNotice;
class PaneroStartPage;
class PaneroStatusLine;
class PaneroStrip;
class PaneroToolHeader;
class PaneroToolHost;
class PaneroTrimMode;
class QLabel;
class QVBoxLayout;
class QListWidget;
class QMenu;
class QToolButton;

/**
 * The Panero Player window (Phase 27, TOOLS-SPEC §3.1, D-057 M1/M3): the
 * video with its controls floating over it (they hide after 2 s while a
 * video plays), the folder's files in the strip, the header and the status
 * line. Audio files show their cover, title, artist and album and the
 * folder as a track list, and follow each other without a gap. Long files
 * resume where they were left. One window: opening another file plays it
 * here.
 */
class PaneroPlayerWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit PaneroPlayerWindow(QWidget *parent = nullptr);
    ~PaneroPlayerWindow() override;

    /// Plays @p paths (one file: its folder is the list) from @p start ms;
    /// -1: where it was left, when it is long (resume). @p trim: the first
    /// file opens in Trim (the file manager's "Trim…").
    void openFiles(const QStringList &paths, qint64 start, bool trim = false);
    QString currentPath() const
    {
        return m_current;
    }

    /// Panero's Undo and Activity, from the plugin's host.
    static void setHost(PaneroToolHost *host);

protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    enum class AtEnd { Stop, Next, Repeat };

    void buildHeader();
    void buildStage();
    void buildControls();
    void buildAudioPage();
    void buildKeys();

    void showStartPage(bool on);
    void play(int row, qint64 start);
    /// The folder's list, read on a worker after openFiles() started to play.
    void listRead(PaneroMediaPlaylist list);
    void fileChanged(const QString &path);
    void updateState();
    void updateTracks();
    void updateFacts();
    void ended();
    void failed(const QString &path, const QString &reason);
    void rememberPosition();
    void arrangeNext();
    void placeOverlays();
    void updateSubtitlePlace();
    void updateAutoHide();
    void updateAwake();
    void setFullScreen(bool on);
    void togglePause();
    void step(int files);
    void changeVolume(int step);
    void setAtEnd(AtEnd atEnd);
    void chooseFile();
    void saveFrame(const QString &suffix);
    void writeFrame(const QImage &frame, const PaneroSavePopup::Result &chosen, const QString &suffix);
    void showInfo();
    void fillOpenIn();
    void showPreview(qint64 ms, const QPoint &anchor);
    void requestPreview(qint64 bucket);
    void fillAudioPage();
    void readTags(int generation, int row, bool chain);
    void beginTrim();
    void endTrim();
    bool trimming() const;
    bool canTrim() const;
    void updateTrimAction();
    void trace(const QString &text) const;

    PaneroMpv *m_player = nullptr;
    bool m_skipping = false; ///< going on past files that cannot be played
    bool m_closeWhenSaved = false; ///< the window was closed while a clip went to its place
    QWidget *m_surface = nullptr;
    QWidget *m_stage = nullptr;
    PaneroStartPage *m_startPage = nullptr;
    QWidget *m_audioPage = nullptr;
    QLabel *m_cover = nullptr;
    QLabel *m_trackTitle = nullptr;
    QLabel *m_trackDetails = nullptr;
    QListWidget *m_trackList = nullptr;
    QLabel *m_message = nullptr;
    PaneroFloatingPanel *m_controls = nullptr;
    PaneroMediaBar *m_bar = nullptr;
    PaneroFullScreen *m_autoHide = nullptr;
    PaneroInhibit *m_awake = nullptr; ///< the display stays on while a film plays
    PaneroNotice *m_notice = nullptr;
    PaneroStrip *m_strip = nullptr;
    PaneroStatusLine *m_status = nullptr;
    PaneroToolHeader *m_header = nullptr;
    QWidget *m_preview = nullptr;
    QLabel *m_previewImage = nullptr;
    QLabel *m_previewTime = nullptr;

    QAction *m_open = nullptr;
    QAction *m_previous = nullptr;
    QAction *m_next = nullptr;
    QAction *m_fullScreen = nullptr;
    QAction *m_saveFrameAction = nullptr;
    QAction *m_info = nullptr;
    QAction *m_openIn = nullptr;
    QAction *m_hostUndo = nullptr;
    QAction *m_frameBack = nullptr;
    QAction *m_frameForward = nullptr;
    QAction *m_trimAction = nullptr;
    PaneroTrimMode *m_trim = nullptr; ///< Trim (MED-3), made when first opened
    QVBoxLayout *m_column = nullptr; ///< the stage, then the strip (or Trim's timeline)
    bool m_trimWhenLoaded = false;
    QToolButton *m_subtitles = nullptr;
    QMenu *m_subtitlesMenu = nullptr;
    QMenu *m_moreMenu = nullptr;
    QMenu *m_openInMenu = nullptr;

    PaneroMediaPlaylist m_list;
    PaneroResumeStore m_positions;
    QString m_current;
    qint64 m_resumedAt = 0;
    bool m_audio = false;
    bool m_wasMaximized = false;
    AtEnd m_atEnd = AtEnd::Next;
    double m_subtitleScale = 1.0;
    int m_subtitlePlace = 100;
    QTimer m_remember; ///< keeps the place every 30 s (a crash loses little)
    QTimer m_clickTimer; ///< a click pauses unless a second click makes it full screen
    int m_tagGeneration = 0;
    int m_listGeneration = 0;
    bool m_tagsStarted = false;
    QString m_pageFor; ///< the file the audio page shows
    QHash<QString, QImage> m_covers;

    QHash<qint64, QImage> m_previews; ///< of the current file, by time
    qint64 m_previewStep = 5000;
    qint64 m_previewWanted = -1;
    qint64 m_previewShown = -1;
    bool m_previewBusy = false;
};

#endif // PANEROPLAYERWINDOW_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGEVIEWER_H
#define PANEROIMAGEVIEWER_H

#include "paneroimagedecoder.h"
#include "paneroimagerotate.h"
#include "paneroimagesaver.h"
#include "panerofilesession.h"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <functional>

class PaneroImageCanvas;
class PaneroStrip;
class PaneroImageInfo;
class PaneroToolHeader;
class PaneroEditorPanel;
class PaneroPrintMode;
class PaneroFloatingPanel;
class PaneroFullScreen;
class PaneroHeaderButton;
class PaneroMediaBar;
class PaneroMediaProvider;
class PaneroMediaView;
class PaneroModeBar;
class PaneroSegmented;
class PaneroNotice;
class PaneroStatusLine;
class QAction;
class QDockWidget;
class QLabel;
class QShortcut;
class QStackedWidget;
class QToolBar;
class QToolButton;
class QTimer;
class QVBoxLayout;

/// A rendered edit preview with its geometry stage, which later tone
/// changes reuse (V4: only the fast tone step runs while a slider moves).
struct PaneroEditPreview {
    QImage geometry;
    QImage image;
    PaneroEditRecipe recipe;
    qint64 baseKey = 0;
    QSize limit;
    bool crop = false;
};

class PaneroImageViewer : public QMainWindow
{
    Q_OBJECT

public:
    static bool supportsPath(const QString &path);
    /// Videos are shown with the photos when Panero Player is installed (PH-1,
    /// TOOLS-SPEC §3.3): they play in the window with a small bar.
    static bool showsVideos();
    /// A video, by its name only (no file is read).
    static bool isVideoName(const QString &path);
    /// What Photos shows: a photo, or with @p videos (showsVideos()) a video.
    static bool showsPath(const QString &path, bool videos)
    {
        return supportsPath(path) || (videos && isVideoName(path));
    }
    /// Panero Player's engine (GUI thread): loaded with its plugin the first
    /// time a video is shown; nullptr without the Player.
    static const PaneroMediaProvider *mediaProvider();
    /// Shows the photos of @p session, which must outlive the window.
    explicit PaneroImageViewer(PaneroFileSession *session);
    void showViewer();
    void enableShowInManager();
    void setMarkedPhotos(const QSet<QString> &marks);
    const QSet<QString> &markedPhotos() const { return m_session->marks(); }
    void finishDelete(const QString &path, bool removed);
    /// After Undo: photos this window moved to the Trash that are back come back into the
    /// viewer at their place, the last one shown (D-046).
    void restoreTrashed();
    /// Panero's Undo (Ctrl+Z), also offered after a rotation.
    void setUndoAction(QAction *undo);
    /// A photo changed on disk outside this window (an undone rotation):
    /// every viewer showing it reloads it.
    static void photoChanged(const QString &path);
    /// Turns @p after back by @p quarterTurns on a worker (Undo of a rotation).
    static void undoRotation(const PaneroImageSave::Source &after, int quarterTurns);
    /// Print, or Photo Sheet with @p sheet (D-053), with the marked photos
    /// or the current one; with @p resume the work left as it was.
    /// @p pdf: Create PDF… (DOC-4), Print with "Save as PDF".
    void beginPrint(bool sheet = false, bool resume = false, bool pdf = false);
    /// Edit on the current photo, now or as soon as it is shown (the file
    /// type's "Edit" in the file manager and Quick View).
    void beginEditWhenReady();

Q_SIGNALS:
    void finished(const QStringList &paths, int current);
    void markChanged(const QString &path, bool marked);
    void deleteRequested(const QString &path);
    void showInManager(const QString &path, const QSet<QString> &marks);
    /// The photo at @p path was turned by @p quarterTurns and saved; @p after
    /// is its new state on disk.
    void photoRotated(const QString &path, int quarterTurns, const PaneroImageSave::Source &after);

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void openPhoto(int row, bool allowSlowRead = false, int page = 0);
    /// The photo at @p row for reading ahead; empty for a video (never read ahead).
    QString photoAt(int row) const;
    /// A video in place of the photo, paused at its first frame (PH-1).
    void showVideo(const QString &path);
    void stopVideo();
    void videoChanged();
    void openVideoInPlayer();
    void browse(int step, bool wrap = false);
    void display(const PaneroImageFrame &frame);
    /// Decode bounds for the photo area in device pixels (HiDPI aware).
    QSize previewBounds() const;
    /// Requests a sharper preview after the photo area grew.
    void refinePreview();
    void updateStatus();
    void toggleFullScreen();
    void restoreWindowSize();
    void saveWindowSize();
    /// Closes the viewer and shows the photo in Panero (double-click).
    void returnToPanero();
    /// Shows or hides the strip; full screen has its own state (owner, V3.1).
    void updateStrip();
    /// The strip below the photo, or out of the layout in full screen without it.
    void placeStrip();
    void toggleFullScreenStrip();
    /// The full screen bar shows a few commands, or all of the header's.
    void setBarExpanded(bool expanded);
    void buildFullScreenCommands();
    QList<QWidget *> floatingControls() const;
    /// A saved copy joins the photos after the current one (owner, V3.1).
    void addSavedCopy(const QString &path);
    /// Viewing in full screen: black, the bars hidden, floating controls
    /// that hide after 2 s. Off while editing in full screen.
    void setImmersive(bool immersive);
    void loadRemotePhoto();
    void advanceAnimation();
    void toggleMark(int row);
    void updateFileActions();
    void updateInfo();
    void choosePhoto(int row);
    void setupEditor();
    void createStatusLine();
    /// A Fit ⇄ 100% button with a zoom menu; every copy shows the same state.
    PaneroHeaderButton *createZoomButton(QWidget *parent);
    void updateZoomButtons();
    void setupFullScreen();
    void positionFullScreenControls();
    /// Full screen: shows the floating controls and the cursor, or hides them.
    void showPhotoMenu(const QPoint &globalPosition);
    void copyImage();
    void copyPath();
    void endPrint();
    void updatePrintStrip();
    /// Photos dropped in Print mode join the strip and the print.
    void addPrintPhotos(const QStringList &paths);
    /// Rotate in View mode: turns and saves the file directly when that keeps
    /// its quality, otherwise opens Edit with the turn staged (D-036 Q2).
    void rotatePhoto(int quarterTurns);
    void startNextRotation();
    void finishRotation();
    void reloadIfShowing(const QString &path);
    void beginEdit(bool crop);
    void endEdit();
    bool confirmLeave(const std::function<void()> &afterSave);
    bool editorKeyEvent(QEvent *event);
    void setBefore(bool before);
    void showBeforeBadge(bool shown);
    void updateCropFrame();
    PaneroEditRecipe previewRecipe(bool crop) const;
    void inspectSource();
    void refreshEditor();
    void startPreview();
    void setSaving(bool saving);
    /// Opens the save window; @p leaving adds Discard Edits. Returns true
    /// only when the edits were discarded (the caller may leave at once).
    bool saveEdit(const std::function<void()> &afterSave = {}, bool leaving = false);
    void runSave(const PaneroImageSave::Options &options);
    /// Save a Copy: the kit's Save popup, then the save (the files it replaces to the Trash first).
    void saveCopy(const PaneroImageSave::Options &chosen, const std::function<void()> &afterSave);
    void finishSave(const PaneroImageSave::Result &result);

    PaneroFileSession *m_session;
    PaneroImageDecoder m_decoder;
    PaneroImageCanvas *m_canvas = nullptr;
    PaneroStrip *m_strip = nullptr;
    QStackedWidget *m_pages = nullptr;
    QWidget *m_messagePage = nullptr;
    QLabel *m_message = nullptr;
    PaneroToolHeader *m_toolbar = nullptr;
    PaneroImageInfo *m_infoPane = nullptr;
    QToolButton *m_stripToggle = nullptr;
    QToolButton *m_load = nullptr;
    QAction *m_previous = nullptr;
    QAction *m_next = nullptr;
    QAction *m_mark = nullptr;
    QAction *m_delete = nullptr;
    QAction *m_fullScreen = nullptr;
    QAction *m_zoomFit = nullptr;
    QAction *m_zoomActual = nullptr;
    QAction *m_zoomDouble = nullptr;
    QAction *m_zoomIn = nullptr;
    QAction *m_zoomOut = nullptr;
    QAction *m_copyImage = nullptr;
    QAction *m_copyPath = nullptr;
    QAction *m_print = nullptr;
    QAction *m_photoSheet = nullptr;
    QAction *m_createPdf = nullptr; ///< DOC-4, in the Print button's menu
    PaneroPrintMode *m_printMode = nullptr;
    QStackedWidget *m_modes = nullptr; ///< the photo pages, or the print page
    bool m_printing = false;
    bool m_infoBeforePrint = false;
    QAction *m_showInManager = nullptr;
    QAction *m_undo = nullptr;
    QList<QPointer<QToolButton>> m_zoomButtons;
    QWidget *m_stripHandle = nullptr;
    PaneroStatusLine *m_statusLine = nullptr;
    QLabel *m_statusName = nullptr;
    QLabel *m_statusDetail = nullptr;
    PaneroNotice *m_notice = nullptr;
    PaneroFloatingPanel *m_fullScreenTitle = nullptr;
    QLabel *m_fullScreenName = nullptr;
    PaneroFloatingPanel *m_fullScreenBar = nullptr;
    PaneroFloatingPanel *m_fullScreenPrevious = nullptr;
    PaneroFloatingPanel *m_fullScreenNext = nullptr;
    PaneroFloatingPanel *m_fullScreenStripPanel = nullptr;
    QToolButton *m_fullScreenStripToggle = nullptr;
    QToolButton *m_fullScreenExpand = nullptr;
    QWidget *m_fullScreenBasic = nullptr;
    QWidget *m_fullScreenMore = nullptr;
    bool m_fullScreenStrip = false;
    bool m_barExpanded = false;
    PaneroFullScreen *m_fullScreenControls = nullptr;
    bool m_immersive = false;
    bool m_wasMaximized = false;
    QAction *m_info = nullptr;
    QAction *m_edit = nullptr;
    QAction *m_crop = nullptr;
    QAction *m_rotateLeft = nullptr;
    QAction *m_rotateRight = nullptr;
    QAction *m_pasteEdit = nullptr;
    QAction *m_undoEdit = nullptr;
    QAction *m_redoEdit = nullptr;
    QAction *m_saveEdit = nullptr;
    PaneroModeBar *m_editBar = nullptr;
    QAction *m_cancelEdit = nullptr;
    PaneroSegmented *m_editTools = nullptr;
    PaneroEditPreview m_previewCache;
    QToolButton *m_beforeButton = nullptr;
    QDockWidget *m_editorDock = nullptr;
    PaneroEditorPanel *m_editor = nullptr;
    QWidget *m_pageControls = nullptr;
    QToolButton *m_previousPage = nullptr;
    QToolButton *m_nextPage = nullptr;
    QLabel *m_pageLabel = nullptr;
    QTimer *m_animationTimer = nullptr;
    QTimer *m_refineTimer = nullptr;
    QVector<QPair<QImage, int>> m_animation;
    int m_animationFrame = 0;
    int m_loopsLeft = 0;
    int m_page = 0;
    QSize m_originalSize;
    QSize m_loadedSize;
    QImage m_baseImage;
    QImage m_editedPreview;
    QSize m_editDisplaySize;
    qint64 m_openedBytes = -1;
    QDateTime m_openedModified;
    bool m_canEdit = false;
    bool m_editing = false;
    /// Edit stays open on the next photo (H7): the tool to reopen, or -1.
    int m_resumeTool = -1;
    bool m_before = false;
    /// Edit was opened for the crop tool (C, or a turn that needs Edit) and
    /// no other tool was used: Esc then also leaves Edit.
    bool m_cropOnly = false;
    /// What the canvas shows of the edit (startPreview skips a render of the same).
    bool m_haveShown = false;
    bool m_shownCrop = false;
    PaneroEditRecipe m_shownRecipe;
    QSize m_shownLimit;
    qint64 m_shownBase = 0;
    QLabel *m_beforeBadge = nullptr;
    bool m_haveSource = false;
    bool m_inspecting = false;
    bool m_saving = false;
    bool m_previewRunning = false;
    bool m_replaceFinishing = false;
    quint64 m_photoRevision = 0;
    quint64 m_inspectionRevision = 0;
    quint64 m_previewRevision = 0;
    quint64 m_renderingRevision = 0;
    PaneroImageSave::Source m_editSource;
    PaneroImageSave::Options m_saveOptions;
    PaneroEditRecipe m_previousEdit;
    QSize m_previousEditSize;
    QString m_previousEditName;
    QFutureWatcher<PaneroImageSave::Source> m_sourceWatcher;
    QFutureWatcher<PaneroEditPreview> m_previewWatcher;
    QFutureWatcher<PaneroImageSave::Result> m_saveWatcher;
    std::function<void()> m_afterSave;
    struct PendingRotation {
        QString path;
        PaneroImageSave::Source source;
        int turns; // an aggregate (C++11)
    };
    QList<PendingRotation> m_rotations; ///< waiting, in order; the first runs
    bool m_rotating = false;
    bool m_closeAfterRotation = false;
    QFutureWatcher<PaneroImageRotate::Result> m_rotateWatcher;
    bool m_waiting = false;
    QList<QShortcut *> m_loadKeys; ///< Enter loads a waiting remote photo
    bool m_allowSlowRead = false;
    bool m_requestedFull = false;
    bool m_refining = false;
    bool m_showInfo = false;
    /// photos trashed from this window: path and the photo that was before it (D-046)
    QList<QPair<QString, QString>> m_trashed;
    // a video (PH-1): Panero Player's view, made when the first video is shown
    QWidget *m_videoPage = nullptr;
    PaneroMediaBar *m_videoBar = nullptr;
    PaneroMediaView *m_videoView = nullptr;
    QTimer *m_videoClick = nullptr; ///< a click plays or pauses unless it becomes a double-click
    bool m_currentVideo = false; ///< the item shown is a video
    bool m_videoOpen = false; ///< the view has it
    bool m_videoPaused = true; ///< as last traced
    QString m_videoFacts; ///< "0:20 · 640 × 360"
};

#endif // PANEROIMAGEVIEWER_H

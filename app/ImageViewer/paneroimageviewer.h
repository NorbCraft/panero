/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGEVIEWER_H
#define PANEROIMAGEVIEWER_H

#include "paneroimagedecoder.h"
#include "paneroimagesaver.h"
#include "paneroviewersession.h"

#include <QMainWindow>
#include <QSet>
#include <QStringList>
#include <functional>

class PaneroImageCanvas;
class PaneroThumbStrip;
class PaneroImageInfo;
class PaneroViewerToolbar;
class PaneroEditorPanel;
class QAction;
class QDockWidget;
class QLabel;
class QStackedWidget;
class QToolBar;
class QToolButton;
class QTimer;
class QVBoxLayout;

class PaneroImageViewer : public QMainWindow
{
    Q_OBJECT

public:
    static bool supportsPath(const QString &path);
    /// Shows the photos of @p session, which must outlive the window.
    explicit PaneroImageViewer(PaneroViewerSession *session);
    void showViewer();
    void enableShowInManager();
    void setMarkedPhotos(const QSet<QString> &marks);
    const QSet<QString> &markedPhotos() const { return m_session->marks(); }
    void finishDelete(const QString &path, bool removed);

Q_SIGNALS:
    void finished(const QStringList &paths, int current);
    void markChanged(const QString &path, bool marked);
    void deleteRequested(const QString &path);
    void showInManager(const QString &path, const QSet<QString> &marks);

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void openPhoto(int row, bool allowSlowRead = false, int page = 0);
    void browse(int step, bool wrap = false);
    void display(const PaneroImageFrame &frame);
    /// Decode bounds for the photo area in device pixels (HiDPI aware).
    QSize previewBounds() const;
    /// Requests a sharper preview after the photo area grew.
    void refinePreview();
    void updateStatus();
    void toggleFullScreen();
    void positionExitControl();
    void loadRemotePhoto();
    void advanceAnimation();
    void toggleMark(int row);
    void updateFileActions();
    void updateInfo();
    void choosePhoto(int row);
    void setupEditor(QVBoxLayout *layout);
    /// A Fit ⇄ 100% button with a zoom menu; every copy shows the same state.
    QToolButton *createZoomButton(QWidget *parent);
    void updateZoomButtons();
    /// Prototype layouts for the owner's choice (V2); removed in V3.
    void applyPrototype();
    void positionOverlays();
    void beginEdit(bool crop);
    void endEdit();
    bool confirmLeave(const std::function<void()> &afterSave);
    bool editorKeyEvent(QEvent *event);
    void setBefore(bool before);
    void inspectSource();
    void refreshEditor();
    void startPreview();
    void setSaving(bool saving);
    void saveEdit(const std::function<void()> &afterSave = {});
    void runSave(const PaneroImageSave::Options &options);
    void finishSave(const PaneroImageSave::Result &result);

    PaneroViewerSession *m_session;
    PaneroImageDecoder m_decoder;
    PaneroImageCanvas *m_canvas = nullptr;
    PaneroThumbStrip *m_strip = nullptr;
    QStackedWidget *m_pages = nullptr;
    QWidget *m_messagePage = nullptr;
    QLabel *m_message = nullptr;
    PaneroViewerToolbar *m_toolbar = nullptr;
    PaneroImageInfo *m_infoPane = nullptr;
    QToolButton *m_stripToggle = nullptr;
    QToolButton *m_load = nullptr;
    QToolButton *m_exitFullScreen = nullptr;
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
    QList<QToolButton *> m_zoomButtons;
    QWidget *m_stripHandle = nullptr;
    QToolBar *m_header = nullptr;
    QLabel *m_headerTitle = nullptr;
    QWidget *m_floatingBar = nullptr;
    QWidget *m_floatingTitleBox = nullptr;
    QLabel *m_floatingTitle = nullptr;
    bool m_classicChrome = true;
    QAction *m_info = nullptr;
    QAction *m_view = nullptr;
    QAction *m_edit = nullptr;
    QAction *m_crop = nullptr;
    QAction *m_rotateLeft = nullptr;
    QAction *m_rotateRight = nullptr;
    QAction *m_pasteEdit = nullptr;
    QAction *m_undoEdit = nullptr;
    QAction *m_redoEdit = nullptr;
    QAction *m_saveEdit = nullptr;
    QToolBar *m_editBar = nullptr;
    QToolButton *m_beforeButton = nullptr;
    QDockWidget *m_editorDock = nullptr;
    PaneroEditorPanel *m_editor = nullptr;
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
    bool m_before = false;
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
    QFutureWatcher<QImage> m_previewWatcher;
    QFutureWatcher<PaneroImageSave::Result> m_saveWatcher;
    std::function<void()> m_afterSave;
    bool m_waiting = false;
    bool m_allowSlowRead = false;
    bool m_requestedFull = false;
    bool m_refining = false;
    bool m_showInfo = false;
};

#endif // PANEROIMAGEVIEWER_H

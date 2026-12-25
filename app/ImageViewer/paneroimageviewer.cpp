/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimageviewer.h"

#include "paneroclosing.h"
#include "paneroinhibit.h"
#include "paneroimagesimilarmode.h"
#include "paneroprintmode.h"
#include "paneroslideshow.h"
#include "../Dialogs/paneromessage.h"
#include "../FileSystem/paneroslowpaths.h"
#include "paneroimagecanvas.h"
#include "paneroimageinfo.h"
#include "paneroeditorpanel.h"
#include "panerofullscreen.h"
#include "paneromaximized.h"
#include "paneromediabar.h"
#include "../Tools/paneromediaview.h"
#include "../Tools/panerotools.h"
#include "paneromodebar.h"
#include "panerotoolicons.h"
#include "../Tools/panerotoolidentity.h"
#include "panerophotostrip.h"
#include "panerotoolchrome.h"
#include "panerotoolheader.h"
#include "../ToolKit/panerowinopen.h"
#include "../panerowording.h"

#include <KAcceleratorManager>
#include <KAcceleratorManager>
#include <KConfigGroup>
#include <KFileItemActions>
#include <KFileItemListProperties>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QAbstractButton>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QMimeDatabase>
#include <QMimeData>
#include <QTransform>
#include <QtConcurrentRun>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QActionGroup>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QShortcut>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyleOptionButton>
#include <QPointer>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace
{
const char viewerDesktopId[] = "io.github.norbcraft.panero.imageviewer";

KConfigGroup viewerSettings()
{
    return KConfigGroup(KSharedConfig::openConfig(), "Image Viewer");
}

/// Tooltips name the shortcut (5.12).
void describe(QAction *action, const QString &tip)
{
    const QKeySequence key = action->shortcut();
    action->setToolTip(key.isEmpty() ? tip : i18nc("@info:tooltip command (shortcut)", "%1 (%2)", tip, key.toString(QKeySequence::NativeText)));
}

QIcon chevronIcon(bool up)
{
    return up ? PaneroToolIcons::icon(QStringLiteral("pan-up-symbolic"))
              : PaneroToolIcons::icon(QStringLiteral("pan-down-symbolic"));
}

/// Groups of the header bar, left to right (D-037).
const QStringList headerOrder{
    QStringLiteral("show-in-panero"), QStringLiteral("previous"), QStringLiteral("next"),
    QStringLiteral("mark"), QStringLiteral("rating"), QStringLiteral("delete"),
    QStringLiteral("space"),
    QStringLiteral("zoom"), QStringLiteral("full-screen"), QStringLiteral("slideshow"),
    QStringLiteral("rotate-left"), QStringLiteral("rotate-right"), QStringLiteral("edit"), QStringLiteral("print"),
    QStringLiteral("info")};
// what goes into the "…" menu of a narrow window, the first one first
const QStringList headerOverflow{
    QStringLiteral("rotate-left"), QStringLiteral("rotate-right"), QStringLiteral("slideshow"), QStringLiteral("rating"),
    QStringLiteral("info"), QStringLiteral("mark"), QStringLiteral("show-in-panero"), QStringLiteral("full-screen"),
    QStringLiteral("zoom"), QStringLiteral("print"), QStringLiteral("delete"), QStringLiteral("edit")};
}

bool PaneroImageViewer::supportsPath(const QString &path)
{
    return PaneroImageDecoder::supportsPath(path);
}

bool PaneroImageViewer::showsVideos()
{
    return PaneroTools::self()->available().contains(QStringLiteral("player"));
}

bool PaneroImageViewer::isVideoName(const QString &path)
{
    const QString type = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
    // ".ts" is TypeScript as often as an MPEG stream: not shown as a video
    return type.startsWith(QLatin1String("video/")) && type != QLatin1String("video/mp2t");
}

const PaneroMediaProvider *PaneroImageViewer::mediaProvider()
{
    static const PaneroMediaProvider *provider = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        provider = PaneroTools::self()->mediaProvider(QStringLiteral("player"));
    }
    return provider;
}

PaneroImageViewer::PaneroImageViewer(PaneroFileSession *session)
    : m_session(session)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowIcon(QIcon::fromTheme(QLatin1String(viewerDesktopId)));
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    m_pages = new QStackedWidget(central);
    m_canvas = new PaneroImageCanvas(m_pages, PaneroImageCanvas::WheelMode::Browse);
    m_messagePage = new QWidget(m_pages);
    m_messagePage->installEventFilter(this);
    auto *messageLayout = new QVBoxLayout(m_messagePage);
    m_message = new QLabel(m_messagePage);
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    m_load = new QToolButton(m_messagePage);
    m_load->setText(i18n("Load image"));
    messageLayout->addStretch();
    messageLayout->addWidget(m_message);
    messageLayout->addWidget(m_load, 0, Qt::AlignHCenter);
    messageLayout->addStretch();
    m_pages->addWidget(m_canvas);
    m_pages->addWidget(m_messagePage);
    // a video (PH-1): Panero Player's view goes on top when the first one is shown
    m_videoPage = new QWidget(m_pages);
    auto *videoLayout = new QVBoxLayout(m_videoPage);
    videoLayout->setContentsMargins(0, 0, 0, 0);
    videoLayout->setSpacing(0);
    m_videoBar = new PaneroMediaBar(m_videoPage);
    m_videoBar->setContentsMargins(10, 4, 10, 4);
    m_videoBar->setOpenInPlayerVisible(true);
    videoLayout->addStretch(1);
    videoLayout->addWidget(m_videoBar);
    // The video page takes the size it is given, as the video view in it: the
    // media bar's width must not raise the window's minimum. With it raised,
    // GNOME Shell did not keep a window maximized that Photos opened
    // maximized (gui-imageviewer-window-test.sh; found integrating Phase 27).
    m_videoPage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_pages->addWidget(m_videoPage);
    m_videoClick = new QTimer(this);
    m_videoClick->setSingleShot(true);
    m_videoClick->setInterval(QApplication::doubleClickInterval());
    connect(m_videoClick, &QTimer::timeout, this, [this]() {
        if (m_videoView && m_videoOpen)
            m_videoView->setPaused(!m_videoView->state().paused);
    });
    connect(m_videoBar, &PaneroMediaBar::pauseRequested, this, [this](bool paused) {
        if (m_videoView && m_videoOpen)
            m_videoView->setPaused(paused);
    });
    connect(m_videoBar, &PaneroMediaBar::seekRequested, this, [this](qint64 ms, bool exact) {
        if (m_videoView && m_videoOpen)
            m_videoView->seek(ms, exact);
    });
    connect(m_videoBar, &PaneroMediaBar::muteRequested, this, [this](bool muted) {
        if (m_videoView)
            m_videoView->setMuted(muted);
    });
    connect(m_videoBar, &PaneroMediaBar::openInPlayerRequested, this, &PaneroImageViewer::openVideoInPlayer);
    m_pages->installEventFilter(this);
    // Print mode (D-052) shows its own page here; the photo pages stay as they are.
    m_modes = new QStackedWidget(central);
    m_modes->addWidget(m_pages);
    layout->addWidget(m_modes, 1);
    m_strip = new PaneroStrip(m_stripPhotos = new PaneroPhotoStripProvider, m_session->paths(), central);
    layout->addWidget(m_strip);
    setCentralWidget(central);
    m_notice = new PaneroNotice(m_pages, central);
    m_unsaved = new PaneroUnsaved(QStringLiteral("photos"), this);
    m_videoAwake = new PaneroInhibit(PaneroInhibit::Idle, this);

    // The header bar (D-037): one slim bar, no status bar.
    m_toolbar = new PaneroToolHeader(i18n("Photos"), QStringLiteral("Image Viewer Header"), this);
    m_toolbar->setObjectName(QStringLiteral("imageViewerToolbar"));
    m_toolbar->setDefaultOrder(headerOrder);
    m_toolbar->setOverflowOrder(headerOverflow);
    addToolBar(Qt::TopToolBarArea, m_toolbar);
    using Group = PaneroToolHeader::Group;
    auto addCommand = [this](const char *id, Group group, const char *icon, const QString &label) {
        return m_toolbar->addCommand(QLatin1String(id), group, PaneroToolIcons::icon(QLatin1String(icon)), label);
    };
    // Short labels (owner, V3 test): the tooltips say more.
    m_previous = addCommand("previous", Group::Navigate, "go-previous", i18n("Previous"));
    m_next = addCommand("next", Group::Navigate, "go-next", i18n("Next"));
    m_previous->setShortcut(QKeySequence(Qt::Key_Left));
    m_next->setShortcut(QKeySequence(Qt::Key_Right));
    m_first = new QAction(i18n("First Photo"), this);
    m_first->setShortcut(QKeySequence(Qt::Key_Home));
    m_last = new QAction(i18n("Last Photo"), this);
    m_last->setShortcut(QKeySequence(Qt::Key_End));
    addActions({m_first, m_last});
    m_mark = m_toolbar->addCommand(QStringLiteral("mark"), Group::Act, PaneroToolIcons::markIcon(), i18n("Mark"));
    m_mark->setCheckable(true);
    m_mark->setShortcut(QKeySequence(Qt::Key_Insert));
    m_mark->setAutoRepeat(false);
    // "Delete" means gone for good on Linux desktops; this moves to the Trash.
    m_delete = addCommand("delete", Group::Act, "user-trash", PANERO_TEXT(i18n("Trash"), i18n("Delete")));
    m_delete->setShortcut(QKeySequence(Qt::Key_Delete));
    m_delete->setAutoRepeat(false);
    setupRating();
    // The photo's name and details are in the status line at the bottom; the
    // window title has the name too (owner, V3 test). The space keeps the
    // left and right groups apart.
    m_toolbar->addSpaceCommand();
    // K-4: one zoom control, − · the level ⌄ · +.
    PaneroHeaderButton *zoom = createZoomButton(m_toolbar);
    zoom->follow(m_toolbar);
    m_toolbar->addWidgetCommand(QStringLiteral("zoom"), Group::View, zoom->icon(), i18n("Zoom"),
                                new PaneroZoomGroup(m_zoomOut, zoom, m_zoomIn, m_toolbar));
    m_fullScreen = addCommand("full-screen", Group::View, "view-fullscreen", i18n("Full Screen"));
    m_fullScreen->setShortcuts({QKeySequence(Qt::Key_F), QKeySequence(Qt::Key_F11)});
    // PH-6: F5 as in presentation programs
    m_slideshowAction = addCommand("slideshow", Group::View, "view-presentation", i18n("Slideshow"));
    m_slideshowAction->setShortcut(QKeySequence(Qt::Key_F5));
    m_slideshowAction->setCheckable(true);
    m_slideshow = new PaneroSlideshow(this);
    setupEditor();
    // Print and Photo Sheet are modes like Edit (D-052, D-053): one header
    // button whose click opens a menu with both (D-054); Ctrl+P and
    // Ctrl+Shift+P.
    m_print = new QAction(paneroUniformIcon(PaneroToolIcons::icon(QStringLiteral("document-print"))), i18n("Print…"), this);
    m_print->setIconText(i18n("Print"));
    m_print->setShortcut(QKeySequence::Print);
    m_photoSheet = new QAction(PaneroToolIcons::icon(QStringLiteral("view-grid")), i18n("Photo Sheet…"), this);
    m_photoSheet->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P));
    // Create PDF… (DOC-4): Print with "Save as PDF", one photo per page
    m_createPdf = new QAction(PaneroToolIcons::icon(QStringLiteral("document-export")), i18n("Create PDF…"), this);
    addActions({m_print, m_photoSheet});
    auto *printButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Menu, m_toolbar);
    printButton->setDefaultAction(m_print);
    printButton->setPopupMode(QToolButton::InstantPopup);
    printButton->setAccessibleName(i18n("Print"));
    KAcceleratorManager::setNoAccel(printButton);
    auto *printMenu = new QMenu(printButton);
    printMenu->addActions({m_print, m_photoSheet, m_createPdf});
    printButton->setMenu(printMenu);
    printButton->follow(m_toolbar);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        connect(printMenu, &QMenu::aboutToShow, this, []() { qInfo("ui: viewer print menu"); });
        QTimer::singleShot(1500, printButton, [printButton]() {
            const QPoint centre = printButton->mapToGlobal(printButton->rect().center());
            qInfo("ui: viewer header print=%d,%d", centre.x(), centre.y());
        });
    }
    setupSimilar();
    m_toolbar->addWidgetCommand(QStringLiteral("print"), Group::Change, m_print->icon(), i18n("Print"), printButton);
    m_info = addCommand("info", Group::Details, "dialog-information", i18n("Info"));
    m_info->setShortcut(QKeySequence(Qt::Key_I));
    m_info->setCheckable(true);
    m_infoPane = new PaneroImageInfo(this);
    KAcceleratorManager::setNoAccel(m_infoPane); // no letters in "File name", "Modified"
    addDockWidget(Qt::RightDockWidgetArea, m_infoPane);
    m_infoPane->hide();
    m_copyImage = new QAction(QIcon::fromTheme(QStringLiteral("edit-copy")), i18n("Copy Image"), this);
    m_copyImage->setShortcut(QKeySequence::Copy);
    m_copyPath = new QAction(i18n("Copy Path"), this);
    m_copyPath->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C));
    addActions({m_copyImage, m_copyPath});
    describe(m_previous, i18n("Previous photo"));
    describe(m_next, i18n("Next photo"));
    describe(m_mark, i18n("Mark this photo; marked photos are selected in the file manager"));
    describe(m_delete, PANERO_TEXT(i18n("Move this photo to the Trash"), i18n("Move this photo to the Recycle Bin")));
    describe(m_fullScreen, i18n("Full screen"));
    describe(m_slideshowAction, i18n("Show the photos one after another in full screen; the marked ones when two or more are marked"));
    describe(m_edit, i18n("Edit this photo"));
    describe(m_info, i18n("Show the photo's details"));
    describe(m_print, i18n("Print the photo, or the marked photos, each on its own paper (Ctrl+P)"));
    describe(m_photoSheet, i18n("Arrange photos of any sizes on sheets, to print or for a photo kiosk (Ctrl+Shift+P)"));

    createStatusLine();
    m_pageControls = new QWidget(statusBar());
    auto *pageLayout = new QHBoxLayout(m_pageControls);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    m_previousPage = new QToolButton(m_pageControls);
    m_previousPage->setIcon(PaneroToolIcons::icon(QStringLiteral("go-previous")));
    m_previousPage->setAutoRaise(true);
    m_previousPage->setAccessibleName(i18n("Previous page"));
    m_previousPage->setToolTip(i18n("Previous page (Ctrl+PgUp)"));
    m_previousPage->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageUp));
    m_pageLabel = new QLabel(m_pageControls);
    m_nextPage = new QToolButton(m_pageControls);
    m_nextPage->setIcon(PaneroToolIcons::icon(QStringLiteral("go-next")));
    m_nextPage->setAutoRaise(true);
    m_nextPage->setAccessibleName(i18n("Next page"));
    m_nextPage->setToolTip(i18n("Next page (Ctrl+PgDown)"));
    m_nextPage->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageDown));
    pageLayout->addWidget(m_previousPage);
    pageLayout->addWidget(m_pageLabel);
    pageLayout->addWidget(m_nextPage);
    statusBar()->addPermanentWidget(m_pageControls);
    m_pageControls->hide();
    // The strip's toggle is in the status line (K-3); in full screen a
    // chevron centred above a shown strip hides it (5.5).
    m_stripHandle = new QWidget(central);
    auto *handleLayout = new QHBoxLayout(m_stripHandle);
    handleLayout->setContentsMargins(0, 0, 0, 0);
    m_stripHandle->setBackgroundRole(QPalette::Window);
    m_stripHandle->setAutoFillBackground(true);
    m_strip->viewport()->setBackgroundRole(QPalette::Window);
    m_strip->setBackgroundRole(QPalette::Window);
    auto *stripHide = new QToolButton(m_stripHandle);
    stripHide->setAutoRaise(true);
    stripHide->setStyleSheet(QStringLiteral("QToolButton { border: none; background: transparent; }"
                                            " QToolButton:hover { background: palette(midlight); border-radius: 4px; }"));
    stripHide->setIcon(chevronIcon(false));
    stripHide->setIconSize(QSize(16, 16));
    stripHide->setFocusPolicy(Qt::NoFocus);
    stripHide->setFixedHeight(18);
    stripHide->setMinimumWidth(48);
    stripHide->setToolTip(i18n("Hide photo strip (Ctrl+Shift+F)"));
    stripHide->setAccessibleName(i18n("Hide Photo Strip"));
    connect(stripHide, &QToolButton::clicked, this, &PaneroImageViewer::toggleFullScreenStrip);
    handleLayout->addStretch();
    handleLayout->addWidget(stripHide);
    handleLayout->addStretch();
    layout->insertWidget(layout->indexOf(m_strip), m_stripHandle);
    m_stripHandle->hide();
    setupRatingFilter();
    m_stripToggle = m_statusLine->addToggle(PaneroToolIcons::icon(QStringLiteral("panero-strip")));
    connect(new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F), this), &QShortcut::activated, this, [this]() {
        if (m_immersive)
            toggleFullScreenStrip();
        else
            m_stripToggle->click();
    });
    m_stripToggle->setChecked(viewerSettings().readEntry("Show Thumbnails", true));
    // Full screen starts without the strip, whatever the window shows, and
    // remembers its own choice (owner, V3.1 test).
    m_fullScreenStrip = viewerSettings().readEntry("Full Screen Thumbnails", false);
    m_barExpanded = viewerSettings().readEntry("Full Screen Bar Expanded", false);
    connect(m_stripToggle, &QToolButton::toggled, this, [this](bool shown) {
        // In full screen the chevron above the strip is full screen's own.
        if (m_immersive) {
            if (shown != m_fullScreenStrip)
                toggleFullScreenStrip();
            return;
        }
        updateStrip();
        auto config = viewerSettings();
        config.writeEntry("Show Thumbnails", shown);
        config.sync();
    });
    connect(m_previousPage, &QToolButton::clicked, this, [this]() { openPhoto(m_session->current(), m_allowSlowRead, m_page - 1); });
    connect(m_nextPage, &QToolButton::clicked, this, [this]() { openPhoto(m_session->current(), m_allowSlowRead, m_page + 1); });
    m_animationTimer = new QTimer(this);
    m_animationTimer->setSingleShot(true);
    connect(m_animationTimer, &QTimer::timeout, this, &PaneroImageViewer::advanceAnimation);
    m_stalePhoto = new QTimer(this);
    m_stalePhoto->setSingleShot(true);
    m_stalePhoto->setInterval(400);
    connect(m_stalePhoto, &QTimer::timeout, this, [this]() {
        // the next photo takes longer: the one before goes
        m_canvas->clear();
        m_pages->setCurrentWidget(m_messagePage);
    });
    m_refineTimer = new QTimer(this);
    m_refineTimer->setSingleShot(true);
    m_refineTimer->setInterval(200);
    connect(m_refineTimer, &QTimer::timeout, this, &PaneroImageViewer::refinePreview);

    connect(m_previous, &QAction::triggered, this, [this]() { browse(-1); });
    connect(m_next, &QAction::triggered, this, [this]() { browse(1); });
    connect(m_first, &QAction::triggered, this, [this]() { browseToEnd(false); });
    connect(m_last, &QAction::triggered, this, [this]() { browseToEnd(true); });
    connect(m_mark, &QAction::triggered, this, [this]() {
        // In Print mode Insert puts the photo in the print or takes it out.
        if (m_printing) {
            m_mark->setChecked(false);
            m_printMode->toggle(m_session->currentPath());
            return;
        }
        toggleMark(m_session->current());
    });
    connect(m_info, &QAction::toggled, this, [this](bool shown) {
        m_showInfo = shown;
        updateInfo();
        m_infoPane->setVisible(shown);
    });
    connect(m_infoPane, &QDockWidget::visibilityChanged, this, [this](bool shown) {
        if (!shown && isVisible() && m_infoPane->isHidden() && !m_infoAside)
            m_info->setChecked(false);
    });
    connect(m_delete, &QAction::triggered, this, [this]() {
        const QString path = m_session->currentPath();
        if (m_editing || m_rotating || m_session->deletePending())
            return;
        if (!PaneroSlowPaths::isSlowPath(path) && !QFileInfo::exists(path)) {
            dropGonePhotos(); // deleted by another program
            return;
        }
        if (!m_session->beginDelete(path))
            return;
        updateFileActions();
        Q_EMIT deleteRequested(path);
    });
    connect(m_fullScreen, &QAction::triggered, this, &PaneroImageViewer::toggleFullScreen);
    connect(m_slideshowAction, &QAction::triggered, this, [this]() {
        if (m_slideshow->isRunning())
            stopSlideshow();
        else
            startSlideshow();
    });
    connect(m_copyImage, &QAction::triggered, this, &PaneroImageViewer::copyImage);
    connect(m_copyPath, &QAction::triggered, this, &PaneroImageViewer::copyPath);
    connect(m_print, &QAction::triggered, this, [this]() {
        if (m_printing)
            m_printMode->go();
        else
            beginPrint(false);
    });
    connect(m_photoSheet, &QAction::triggered, this, [this]() { beginPrint(true); });
    connect(m_createPdf, &QAction::triggered, this, [this]() { beginPrint(false, false, true); });
    connect(m_strip, &PaneroStrip::itemChosen, this, [this](int row) {
        choosePhoto(row);
    });
    connect(m_strip, &PaneroStrip::markRequested, this, [this](int row) {
        if (m_printing)
            m_printMode->toggle(m_session->pathAt(row));
        else
            toggleMark(row);
    });
    connect(m_canvas, &PaneroImageCanvas::browseRequested, this, [this](int step) { browse(step); });
    // A double-click goes back to Panero (owner, V3.1 test: D1 b); a middle
    // click switches full screen unless it is turned off in the settings.
    connect(m_canvas, &PaneroImageCanvas::photoDoubleClicked, this, &PaneroImageViewer::returnToPanero);
    connect(m_canvas, &PaneroImageCanvas::middleClicked, this, [this]() {
        if (viewerSettings().readEntry("Middle Click Full Screen", true))
            toggleFullScreen();
    });
    m_canvas->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_canvas, &QWidget::customContextMenuRequested, this, [this]() { showPhotoMenu(QCursor::pos()); });
    connect(m_canvas, &PaneroImageCanvas::zoomChanged, this, [this]() {
        updateStatus();
        updateZoomButtons();
        requestFullPhoto();
    });
    connect(m_load, &QToolButton::clicked, this, &PaneroImageViewer::loadRemotePhoto);
    connect(&m_decoder, &PaneroImageDecoder::frameReady, this, [this](const QString &path, const PaneroImageFrame &frame) {
        // cloud and network photos: the strip never reads them itself (D-046)
        if (frame.status == PaneroImageFrame::Status::Ready && PaneroSlowPaths::isSlowPath(path))
            m_strip->offerThumbnail(path, frame.image);
        // a photo still being read when a video was chosen
        if (m_currentVideo)
            return;
        display(frame);
    });
    connect(&m_decoder, &PaneroImageDecoder::neighbourReady, this, [this](const QString &path, const PaneroImageFrame &frame) {
        if (PaneroSlowPaths::isSlowPath(path))
            m_strip->offerThumbnail(path, frame.image); // the photo fetched ahead (D-047)
    });
    connect(&m_rotateWatcher, &QFutureWatcher<PaneroImageRotate::Result>::finished, this, &PaneroImageViewer::finishRotation);
    // Space: a slideshow pauses and plays (PH-6); a video plays and pauses (PH-1, as in Quick View and the Player)
    connect(new QShortcut(QKeySequence(Qt::Key_Space), this), &QShortcut::activated, this, [this]() {
        if (m_slideshow->isRunning())
            setSlideshowPaused(!m_slideshow->isPaused());
        else if (m_currentVideo && m_videoView && m_videoOpen && m_pages->currentWidget() == m_videoPage)
            m_videoView->setPaused(!m_videoView->state().paused);
        else
            browse(1, true);
    });
    connect(new QShortcut(QKeySequence(Qt::Key_Backspace), this), &QShortcut::activated, this, [this]() { browse(-1, true); });
    connect(new QShortcut(QKeySequence(Qt::Key_Escape), this), &QShortcut::activated, this, [this]() {
        if (similarActive()) {
            endSimilar();
            return;
        }
        if (m_printing) {
            // Esc leaves the crop step first, as it was.
            if (m_printMode->cropping())
                m_printMode->cancelCrop();
            else
                endPrint(); // the photos and crops stay until the window closes
            return;
        }
        // A slideshow ends with full screen.
        if (m_slideshow->isRunning()) {
            stopSlideshow();
            if (isFullScreen())
                toggleFullScreen();
            return;
        }
        // In the crop tool Esc first undoes the tool's changes (8.2).
        if (m_editing && m_editor->showingCrop()) {
            const bool leave = m_cropOnly;
            m_editor->cancelCrop();
            if (leave && confirmLeave([this]() { endEdit(); }))
                endEdit();
        } else if (isFullScreen())
            toggleFullScreen();
        else if (m_editing) {
            if (confirmLeave([this]() { endEdit(); }))
                endEdit();
        }
        else if (!m_showInManager && m_session->current() >= 0)
            returnToPanero(); // opened from a panel
        else
            close();
    });
    // Enter loads a remote photo, only while one waits: otherwise the key
    // belongs to the fields (a size typed in Print, Edit's Resize; D-054).
    for (const auto key : {Qt::Key_Return, Qt::Key_Enter}) {
        auto *shortcut = new QShortcut(QKeySequence(key), this);
        shortcut->setEnabled(false);
        connect(shortcut, &QShortcut::activated, this, &PaneroImageViewer::loadRemotePhoto);
        m_loadKeys.append(shortcut);
    }

    m_toolbar->restoreCommands();
    // Labels such as Fit, Edit and Undo get no keyboard underline.
    KAcceleratorManager::setNoAccel(m_toolbar);
    KAcceleratorManager::setNoAccel(m_notice);
    // The photo sits on the window colour of the light or dark theme (Q7).
    m_canvas->viewport()->setBackgroundRole(QPalette::Window);
    setupFullScreen();
    updateStrip();
    // after the widgets: the size and the maximized state are the last thing set before showing
    restoreWindowSize();
    openPhoto(m_session->current());
}

void PaneroImageViewer::showViewer()
{
    // Its own app ID and window class (D-055), so the dock shows Photos' icon.
    PaneroToolIdentity::show(this, QStringLiteral("imageviewer"));
}

void PaneroImageViewer::enableShowInManager()
{
    m_showInManager = m_toolbar->addCommand(QStringLiteral("show-in-panero"), PaneroToolHeader::Group::Navigate,
                                            PaneroToolIcons::icon(QStringLiteral("system-file-manager")),
                                            i18n("Show in Panero"));
    m_showInManager->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));
    describe(m_showInManager, i18n("Show this photo in Panero"));
    m_toolbar->restoreCommands();
    connect(m_showInManager, &QAction::triggered, this, [this]() {
        auto showManager = [this]() {
            endEdit();
            Q_EMIT showInManager(m_session->currentPath(), m_session->marks());
        };
        if (m_session->current() >= 0 && confirmLeave(showManager))
            showManager();
    });
}

void PaneroImageViewer::setUndoAction(QAction *undo)
{
    m_undo = undo;
    addAction(undo);
}

void PaneroImageViewer::openPhoto(int row, bool allowSlowRead, int page)
{
    // Panero (D-045): photos in cloud and network folders load when they are shown, as in
    // Windows: opening the viewer on a photo, or moving to the next one, is the user's
    // request to read it (the drive keeps or frees the copy as its setting says). The next
    // photo is fetched ahead. Panels, thumbnails and Quick View still never read them.
    allowSlowRead = true;
    stopVideo();
    ++m_photoRevision;
    ++m_previewRevision;
    m_baseImage = QImage();
    m_editedPreview = QImage();
    m_editDisplaySize = QSize();
    m_haveSource = false;
    m_canEdit = false;
    m_editSource = PaneroImageSave::Source();
    m_session->setCurrent(row);
    m_currentVideo = isVideoName(m_session->currentPath()) && !supportsPath(m_session->currentPath());
    m_videoFacts.clear();
    m_slideshow->photoAsked(); // the time starts when it is shown; showVideo() holds the show while a video plays
    readRating();
    if (m_ratingFilter > 0)
        applyRatingFilter(); // a photo rated down leaves the strip once another shows
    if (m_printing)
        m_printMode->showPhoto(m_session->currentPath());
    m_page = page;
    // Turns still waiting for the previous photo's inspection were not shown.
    for (int i = m_rotations.size() - 1; i >= 0; --i) {
        if (m_rotations.at(i).source.path.isEmpty())
            m_rotations.removeAt(i);
    }
    m_animationTimer->stop();
    m_animation.clear();
    m_waiting = false;
    for (QShortcut *shortcut : qAsConst(m_loadKeys))
        shortcut->setEnabled(false);
    m_allowSlowRead = allowSlowRead;
    m_requestedFull = false;
    m_refining = false;
    m_refineTimer->stop();
    m_originalSize = QSize();
    m_loadedSize = QSize();
    m_pageControls->hide();
    m_load->hide();
    // No "Opening image…" while browsing (owner, 0.8.0~dev.2: it flashed in the
    // middle when scrolling fast): the photo before stays until the next one is
    // read, for a moment at most; after a video, a message or at the start the
    // page is empty.
    m_message->clear();
    if (m_pages->currentWidget() == m_canvas && !m_currentVideo && !m_canvas->isEmpty()) {
        m_stalePhoto->start();
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: image viewer keeps the photo before while reading the next");
    } else {
        m_stalePhoto->stop();
        m_canvas->clear();
        m_pages->setCurrentWidget(m_messagePage);
    }
    m_strip->setCurrentRow(row);
    updateFileActions();
    updateInfo();
    // Qt adds " — Panero" (the application's display name), so the title
    // reads "photo.jpg — Panero" (Q13).
    setWindowTitle(QFileInfo(m_session->pathAt(row)).fileName());
    updateStatus();
    if (m_currentVideo) {
        m_resumeTool = -1; // Edit does not stay open on a video
        showVideo(m_session->pathAt(row));
        return;
    }
    // the photos fetched ahead: the next and previous in the strip or the slideshow (PH-6), never a video (PH-1)
    m_decoder.show(m_session->pathAt(row), previewBounds(), photoAt(m_session->paths().indexOf(neighbourPath(1))),
                   photoAt(m_session->paths().indexOf(neighbourPath(-1))), allowSlowRead, page);
}

QString PaneroImageViewer::photoAt(int row) const
{
    const QString path = m_session->pathAt(row);
    return isVideoName(path) && !supportsPath(path) ? QString() : path;
}

void PaneroImageViewer::showVideo(const QString &path)
{
    const PaneroMediaProvider *provider = mediaProvider();
    if (!provider) {
        m_message->setText(i18n("Videos play in Panero Player, which is not part of this installation."));
        return;
    }
    if (!m_videoView) {
        m_videoView = provider->createView(m_videoPage);
        QWidget *view = m_videoView->widget();
        view->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        view->installEventFilter(this);
        auto *layout = static_cast<QVBoxLayout *>(m_videoPage->layout());
        delete layout->takeAt(0); // the stretch kept the bar at the bottom
        layout->insertWidget(0, view, 1);
        m_videoView->setListener([this]() {
            videoChanged();
        });
    }
    // shown paused at its first frame; Space, a click or the bar plays it. In a
    // slideshow it plays, to its end or its first 10 s (TOOLS-SPEC §3.3).
    const bool play = m_slideshow->isRunning() && !m_slideshow->isPaused();
    m_videoPaused = !play;
    m_videoEnded = false;
    m_videoBar->setState(0, 0, !play, m_videoView->state().muted);
    m_videoView->open(path, 0, play);
    m_videoOpen = true;
    m_slideshow->setOnVideo(true);
    m_pages->setCurrentWidget(m_videoPage);
    m_videoPage->setFocus();
    updateFileActions();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        qInfo("ui: image viewer video %s print=%d edit=%d mark=%d trash=%d", qPrintable(QFileInfo(path).fileName()), int(m_print->isEnabled()),
              int(m_edit->isEnabled()), int(m_mark->isEnabled()), int(m_delete->isEnabled()));
        QTimer::singleShot(300, this, [this]() {
            QToolButton *open = m_videoBar->openInPlayerButton();
            if (m_videoOpen && open->isVisible()) {
                const QPoint at = open->mapToGlobal(open->rect().center());
                qInfo("ui: image viewer video open-in-player=%d,%d", at.x(), at.y());
            }
        });
    }
    // the length and the size for the status line, read in a worker
    const quint64 revision = m_photoRevision;
    auto *watcher = new QFutureWatcher<PaneroMediaProvider::Probe>(this);
    connect(watcher, &QFutureWatcher<PaneroMediaProvider::Probe>::finished, this, [this, watcher, revision]() {
        const PaneroMediaProvider::Probe probe = watcher->result();
        watcher->deleteLater();
        if (revision != m_photoRevision)
            return;
        QStringList facts;
        if (probe.duration > 0)
            facts << PaneroMediaBar::timeText(probe.duration, probe.duration);
        if (probe.size.isValid())
            facts << QStringLiteral("%1 × %2").arg(probe.size.width()).arg(probe.size.height());
        m_videoFacts = facts.join(QStringLiteral(" · "));
        if (probe.duration > 0)
            m_videoBar->setState(0, probe.duration, true, m_videoView->state().muted);
        updateStatus();
    });
    watcher->setFuture(QtConcurrent::run([provider, path]() {
        return provider->probe(path, 0);
    }));
}

void PaneroImageViewer::stopVideo()
{
    m_videoClick->stop();
    if (m_videoView && m_videoOpen)
        m_videoView->close();
    m_videoOpen = false;
    m_videoAwake->release();
}

void PaneroImageViewer::videoChanged()
{
    if (!m_videoView || !m_videoOpen)
        return;
    const PaneroMediaView::State state = m_videoView->state();
    m_videoBar->setState(state.position, state.duration, state.paused, state.muted);
    if (!state.paused && !state.ended && state.error.isEmpty())
        m_videoAwake->hold(i18n("A video is playing"));
    else
        m_videoAwake->release();
    if (state.paused != m_videoPaused) {
        m_videoPaused = state.paused;
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: image viewer video paused %d at %lld", int(state.paused), static_cast<long long>(state.position));
    }
    if (state.ended && !m_videoEnded) {
        m_videoEnded = true;
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: image viewer video ended");
        m_slideshow->videoEnded();
    }
    if (!state.error.isEmpty() && m_pages->currentWidget() == m_videoPage) {
        m_message->setText(i18n("This video cannot be played: %1", state.error));
        m_load->hide();
        m_pages->setCurrentWidget(m_messagePage);
        m_slideshow->setOnVideo(false); // a slideshow moves on after its interval
    }
}

void PaneroImageViewer::openVideoInPlayer()
{
    if (!m_currentVideo || !m_videoView || !m_videoOpen)
        return;
    // the Player continues at the time shown here (TOOLS-SPEC §1.4, §3.3)
    const PaneroMediaView::State state = m_videoView->state();
    const QString position = state.ended || state.position < 500 ? QString() : QString::number(state.position);
    m_videoView->setPaused(true);
    if (!PaneroTools::self()->open(QStringLiteral("player"), {QUrl::fromLocalFile(m_session->currentPath()).toString()}, position, QString()))
        PaneroMessage::error(this, i18n("Panero Player cannot be used") + QLatin1Char('\n') + PaneroTools::self()->lastError());
}

QSize PaneroImageViewer::previewBounds() const
{
    // The photo area before the first layout is unknown; the window is an upper bound.
    const QSize logical = isVisible() ? m_pages->size() : size();
    return (QSizeF(logical.expandedTo(QSize(320, 240))) * devicePixelRatioF()).toSize();
}

void PaneroImageViewer::refinePreview()
{
    if (m_editing || m_editSource.hasSidecar || m_requestedFull || m_refining || isTurning() || !m_animation.isEmpty()
        || !m_originalSize.isValid() || m_pages->currentWidget() != m_canvas || m_session->current() < 0 || m_session->current() >= m_session->count())
        return;
    const QSize bounds = previewBounds();
    // Only a clearly larger frame is worth a new decode.
    const QSize wanted = PaneroImageDecoder::previewSize(m_originalSize, bounds);
    if (wanted.width() <= m_loadedSize.width() * 1.1 && wanted.height() <= m_loadedSize.height() * 1.1)
        return;
    m_refining = true;
    m_decoder.show(m_session->currentPath(), bounds, m_session->pathAt(m_session->current() + 1), m_session->pathAt(m_session->current() - 1),
                   m_allowSlowRead, m_page);
}

void PaneroImageViewer::requestFullPhoto()
{
    if (!m_editing && !m_editSource.hasSidecar && m_animation.isEmpty() && !m_canvas->isFitted() && !m_requestedFull && !isTurning()
        && m_originalSize.isValid() && m_loadedSize.width() < m_originalSize.width() * m_canvas->effectiveZoom() * devicePixelRatioF()) {
        m_requestedFull = true;
        m_decoder.show(m_session->currentPath(), QSize(), {}, {}, m_allowSlowRead, m_page);
    }
}

bool PaneroImageViewer::isTurning() const
{
    const QString path = m_session->currentPath();
    return std::any_of(m_rotations.cbegin(), m_rotations.cend(), [&path](const PendingRotation &rotation) { return rotation.path == path; });
}

void PaneroImageViewer::browse(int step, bool wrap)
{
    // ← and → in a slideshow: its order, and the time starts again
    if (m_slideshow->isRunning()) {
        const int row = m_session->paths().indexOf(neighbourPath(step));
        m_slideshow->restartTimer();
        if (row >= 0)
            choosePhoto(row);
        return;
    }
    // The photos the strip's rating filter leaves out are passed over.
    const int count = m_session->count();
    const int direction = step < 0 ? -1 : 1;
    int row = m_session->current();
    for (int tried = 0; tried < count; ++tried) {
        row += direction;
        if (wrap)
            row = (row + count) % count;
        if (row < 0 || row >= count || row == m_session->current())
            return;
        if (passesFilter(m_session->pathAt(row))) {
            choosePhoto(row);
            return;
        }
    }
}

void PaneroImageViewer::browseToEnd(bool last)
{
    // of the photos the strip shows, or of the slideshow in its order
    const bool show = m_slideshow->isRunning();
    const QStringList photos = show ? m_slideshow->order() : m_session->paths();
    for (int i = 0; i < photos.size(); ++i) {
        const QString path = photos.at(last ? photos.size() - 1 - i : i);
        const int row = show ? m_session->paths().indexOf(path) : last ? photos.size() - 1 - i : i;
        if (row < 0 || (!show && !passesFilter(path)))
            continue;
        if (show)
            m_slideshow->restartTimer();
        choosePhoto(row);
        return;
    }
}

void PaneroImageViewer::choosePhoto(int row)
{
    if (row == m_session->current() || row < 0 || row >= m_session->count())
        return;
    // The row is looked up again: saving first may add a copy before it.
    // Edit stays open with the same tool on the next photo (H7, Q4).
    const QString path = m_session->pathAt(row);
    const int tool = m_editing ? int(m_editor->tool()) : -1;
    auto next = [this, path, tool]() {
        endEdit();
        const int target = m_session->paths().indexOf(path);
        if (target >= 0) {
            // Set first: a prefetched photo is shown within openPhoto().
            m_resumeTool = tool;
            openPhoto(target);
        }
    };
    if (confirmLeave(next))
        next();
    else
        m_strip->setCurrentRow(m_session->current());
}

void PaneroImageViewer::display(const PaneroImageFrame &frame)
{
    // read before the photo was turned: the turned one is asked for when it is written
    if (m_originalSize.isValid() && isTurning())
        return;
    if (m_requestedFull || m_refining) {
        if (!m_editing && !m_editSource.hasSidecar && frame.status == PaneroImageFrame::Status::Ready) {
            m_loadedSize = frame.image.size();
            if (m_refining)
                m_baseImage = frame.image;
            m_canvas->replaceFrame(frame.image);
        }
        m_refining = false;
        return;
    }
    m_stalePhoto->stop();
    m_slideshow->photoShown();
    if (frame.status == PaneroImageFrame::Status::Ready) {
        m_originalSize = frame.originalSize;
        m_loadedSize = frame.image.size();
        m_baseImage = frame.image;
        m_openedBytes = frame.sourceBytes;
        m_openedModified = frame.sourceModified;
        m_canEdit = frame.canEdit;
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: image viewer decoded %s %dx%d", qPrintable(QFileInfo(m_session->currentPath()).suffix()),
                  m_originalSize.width(), m_originalSize.height());
        updateFileActions();
        updateInfo();
        m_pageControls->setVisible(frame.pageCount > 1);
        m_pageLabel->setText(i18n("Page %1 of %2", m_page + 1, frame.pageCount));
        m_previousPage->setEnabled(m_page > 0);
        m_nextPage->setEnabled(m_page + 1 < frame.pageCount);
        m_pages->setCurrentWidget(m_canvas);
        if (!frame.animationNote.isEmpty() && m_notedAnimation != m_session->currentPath()) {
            m_notedAnimation = m_session->currentPath();
            m_notice->showMessage(frame.animationNote);
            if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                qInfo("ui: image viewer animation does not play");
        }
        // replaced by another program since its thumbnail was read
        if (m_stripPhotos->isOutdated(m_session->currentPath(), frame.sourceModified))
            m_strip->refreshKey(m_session->currentPath());
        m_animation = frame.animation;
        m_animationFrame = 0;
        m_loopsLeft = frame.loops;
        m_canvas->setImage(m_animation.isEmpty() ? frame.image : m_animation.first().first, frame.originalSize);
        if (!m_animation.isEmpty())
            m_animationTimer->start(m_animation.first().second);
        // Also decides how Rotate works for this photo (in place or in Edit).
        if (m_canEdit)
            inspectSource();
        m_canvas->setFocus();
        if (!m_canEdit)
            m_resumeTool = -1;
        findUnsavedEdit();
        resumeEdit();
        if (m_keptEditSize.isValid() && m_keptFromLastTime && !m_editing && !m_slideshow->isRunning() && !m_printing) {
            const QString path = m_session->currentPath();
            m_notice->showMessage(i18n("Your changes to “%1” were not saved when Panero ended.", QFileInfo(path).fileName()), i18n("Continue"),
                                  [this, path]() {
                if (m_session->currentPath() == path)
                    beginEditWhenReady();
            });
        }
        return;
    }
    m_resumeTool = -1;
    m_keptEditSize = QSize();

    m_waiting = frame.status == PaneroImageFrame::Status::NeedsExplicitLoad;
    for (QShortcut *shortcut : qAsConst(m_loadKeys))
        shortcut->setEnabled(m_waiting);
    m_load->setVisible(m_waiting);
    m_message->setText(m_waiting ? i18n("Press Enter or click Load image to read this remote photo.") : frame.error);
    m_canvas->clear(); // the photo before, if it was still shown
    m_pages->setCurrentWidget(m_messagePage);
    if (frame.status == PaneroImageFrame::Status::Gone)
        dropGonePhotos();
}

void PaneroImageViewer::dropGonePhotos()
{
    if (m_editing || m_saving || m_printing || similarActive() || m_session->deletePending())
        return;
    const QStringList paths = m_session->paths();
    const QString shown = m_session->currentPath();
    auto *watcher = new QFutureWatcher<QStringList>(this);
    connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher, shown]() {
        const QStringList gone = watcher->result();
        watcher->deleteLater();
        if (gone.isEmpty() || m_editing || m_saving || m_printing || similarActive() || m_session->deletePending())
            return;
        applyRemoval(m_session->remove(gone));
        m_notice->showMessage(gone.size() == 1 ? i18n("“%1” is no longer there.", QFileInfo(gone.first()).fileName())
                                               : i18np("%1 photo is no longer there.", "%1 photos are no longer there.", gone.size()));
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: image viewer gone %d left %d", int(gone.size()), m_session->count());
    });
    watcher->setFuture(QtConcurrent::run([paths, shown]() {
        // All of them at once. When the whole folder or drive is away, or nothing would be
        // left, the list stays: it may come back.
        QStringList gone;
        bool left = false;
        const bool folder = QFileInfo(QFileInfo(shown).absolutePath()).isDir();
        for (const QString &path : paths) {
            if (path != shown && PaneroSlowPaths::isSlowPath(path))
                left = true; // (not asked for)
            else if (QFileInfo::exists(path))
                left = true;
            else
                gone.append(path);
        }
        return folder && left ? gone : QStringList();
    }));
}

void PaneroImageViewer::advanceAnimation()
{
    if (m_animation.isEmpty())
        return;
    ++m_animationFrame;
    if (m_animationFrame == m_animation.size()) {
        if (m_loopsLeft == 0)
            return;
        if (m_loopsLeft > 0)
            --m_loopsLeft;
        m_animationFrame = 0;
    }
    const auto &frame = m_animation.at(m_animationFrame);
    m_canvas->replaceFrame(frame.first);
    m_animationTimer->start(frame.second);
}

bool PaneroImageViewer::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_pages && m_immersive && (event->type() == QEvent::Resize || event->type() == QEvent::Move))
        positionFullScreenControls();
    if (m_printing && m_printMode->keyEvent(event))
        return true;
    if (editorKeyEvent(event))
        return true;
    if (watched == m_beforeButton && event->type() == QEvent::UngrabMouse)
        setBefore(false);
    if (m_videoView && watched == m_videoView->widget()) {
        // a click plays or pauses; a double-click goes back to Panero, as on a photo
        if (event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
            m_videoClick->start();
            return true;
        }
        if (event->type() == QEvent::MouseButtonDblClick && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
            m_videoClick->stop();
            returnToPanero();
            return true;
        }
    }
    // the wheel goes on past a video as past a photo (owner, 0.8.0~dev.2: it stopped at a video)
    if (event->type() == QEvent::Wheel && (watched == m_videoPage || (m_videoView && watched == m_videoView->widget()))) {
        auto *wheel = static_cast<QWheelEvent *>(event);
        if (!(wheel->modifiers() & Qt::ControlModifier)) {
            if (const int step = m_videoWheel.take(wheel))
                browse(step);
        }
        wheel->accept();
        return true;
    }
    if (watched == m_messagePage && m_waiting && event->type() == QEvent::MouseButtonRelease
        && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
        loadRemotePhoto();
        return true;
    }
    return QMainWindow::eventFilter(watched, event);
}

void PaneroImageViewer::updateStatus()
{
    if (m_session->current() < 0)
        return;
    const QString name = QFileInfo(m_session->currentPath()).fileName();
    QString detail = i18n("%1 of %2", m_session->current() + 1, m_session->count());
    if (m_ratingFilter > 0) {
        // the position among the photos the filter shows
        int shown = 0;
        int position = 0;
        for (int row = 0; row < m_session->count(); ++row) {
            if (row == m_session->current() || passesFilter(m_session->pathAt(row))) {
                ++shown;
                if (row == m_session->current())
                    position = shown;
            }
        }
        detail = i18nc("@info position among the filtered photos; stars", "%1 of %2 with %3 or more", position, shown,
                       QString(m_ratingFilter, QChar(0x2605)));
    }
    if (m_originalSize.isValid())
        detail = i18nc("@info position · pixel size", "%1 · %2 × %3", detail, m_originalSize.width(), m_originalSize.height());
    else if (m_currentVideo && !m_videoFacts.isEmpty())
        detail = i18nc("@info position · a video's length and size", "%1 · %2", detail, m_videoFacts);
    if (m_rating > 0)
        detail = i18nc("@info details · stars", "%1 · %2", detail, PaneroImageRating::starText(m_rating));
    if (!m_session->marks().isEmpty())
        detail = i18nc("@info details · marks", "%1 · %2", detail, i18np("1 marked", "%1 marked", m_session->marks().size()));
    // Long names are shortened in the middle; the tooltip has the whole name.
    const int room = qMax(120, width() / 2);
    m_statusName->setText(m_statusName->fontMetrics().elidedText(name, Qt::ElideMiddle, room));
    m_statusName->setToolTip(name);
    m_statusDetail->setText(detail);
    QString position = i18n("%1 of %2", m_session->current() + 1, m_session->count());
    if (m_rating > 0)
        position = i18nc("@info position  stars", "%1   %2", position, PaneroImageRating::starText(m_rating));
    m_fullScreenName->setText(i18nc("@info name  details", "%1   %2", name, position));
    if (m_immersive)
        positionFullScreenControls();
}

void PaneroImageViewer::setMarkedPhotos(const QSet<QString> &marks)
{
    m_session->setMarks(marks);
    m_strip->setMarks(m_session->marks());
    updateFileActions();
    updateStatus();
}

void PaneroImageViewer::toggleMark(int row)
{
    if (!m_session->isValidRow(row))
        return;
    const bool marked = m_session->toggleMark(row);
    m_strip->setMarks(m_session->marks());
    updateFileActions();
    updateStatus();
    Q_EMIT markChanged(m_session->pathAt(row), marked);
}

void PaneroImageViewer::updateFileActions()
{
    const bool havePhoto = m_session->current() >= 0;
    m_previous->setEnabled(m_session->current() > 0);
    m_next->setEnabled(havePhoto && m_session->current() < m_session->count() - 1);
    // Edit, Print and Similar Photos have sliders, sheets and a list with their own Home and End
    for (QAction *end : {m_first, m_last})
        end->setEnabled(havePhoto && !m_editing && !m_printing && !similarActive());
    m_mark->setEnabled(havePhoto);
    m_mark->setChecked(havePhoto && m_session->marks().contains(m_session->currentPath()));
    m_delete->setEnabled(!m_editing && !m_printing && !m_rotating && !m_ratingBusy && havePhoto && !m_session->deletePending());
    // A rating waits for a rotation or an inspection of the photo (startNextRating()).
    m_ratingReason = havePhoto ? PaneroImageRating::unavailableReason(m_session->currentPath()) : QString();
    m_ratingButton->setEnabled(havePhoto && !m_editing && !m_printing && !m_saving && !m_session->deletePending() && m_ratingReason.isEmpty());
    updateRatingActions();
    m_info->setEnabled(m_showInfo || (havePhoto && m_originalSize.isValid()));
    m_copyImage->setEnabled(havePhoto && m_originalSize.isValid());
    m_copyPath->setEnabled(havePhoto);
    m_fullScreen->setEnabled(!m_editing && !m_printing);
    m_slideshowAction->setEnabled(!m_editing && !m_printing && m_session->count() >= 2);
    // a video: no Print, Photo Sheet, Create PDF or Edit (PH-1); marks, Trash and Copy Path work
    m_print->setEnabled(m_printing || (havePhoto && !m_editing && !m_saving && !m_currentVideo));
    m_photoSheet->setEnabled(havePhoto && !m_editing && !m_saving && !m_currentVideo);
    m_createPdf->setEnabled(havePhoto && !m_editing && !m_saving && !m_currentVideo);
    m_similarAction->setEnabled(m_session->count() >= 2 && !m_editing && !m_printing && !m_saving);
    if (similarActive())
        m_similarMode->setMarks(m_session->marks());
    // zoom is the photo's; a video fits the window
    for (QAction *zoom : {m_zoomFit, m_zoomActual, m_zoomDouble, m_zoomIn, m_zoomOut})
        if (zoom)
            zoom->setEnabled(!m_currentVideo);
    for (QToolButton *button : qAsConst(m_zoomButtons))
        if (button)
            button->setEnabled(!m_currentVideo);
    const bool editable = m_canEdit && !m_saving && !m_printing && !m_session->deletePending() &&
        (m_haveSource || !PaneroImageSave::isRaw(m_session->pathAt(m_session->current())));
    for (auto *action : {m_crop, m_rotateLeft, m_rotateRight})
        action->setEnabled(editable);
    m_edit->setEnabled(m_editing ? !m_saving : editable && !m_rotating && !m_ratingBusy);
    // Rotate says whether it saves the photo directly or opens Edit (Q2).
    QString how;
    if (m_editing)
        how = i18n("Turns the photo in the edit.");
    else if (m_haveSource && m_editSource.rotateInPlace)
        how = i18n("The photo is saved turned, without quality loss. Undo with Ctrl+Z.");
    else if (m_haveSource)
        how = m_editSource.rotateReason;
    describe(m_rotateLeft, i18n("Rotate left"));
    describe(m_rotateRight, i18n("Rotate right"));
    if (!how.isEmpty()) {
        m_rotateLeft->setToolTip(m_rotateLeft->toolTip() + QLatin1Char('\n') + how);
        m_rotateRight->setToolTip(m_rotateRight->toolTip() + QLatin1Char('\n') + how);
    }
}

void PaneroImageViewer::setInfoAside(bool aside)
{
    if (aside) {
        m_infoAside = m_infoPane->isVisible();
        m_infoPane->hide();
    } else if (m_infoAside) {
        m_infoPane->show();
        m_infoAside = false;
        updateInfo();
    }
}

void PaneroImageViewer::updateInfo()
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: viewer info on=%d visible=%d", int(m_showInfo), int(m_infoPane->isVisible()));
    if (m_showInfo && m_session->current() >= 0 && m_originalSize.isValid())
        m_infoPane->setPhoto(m_session->currentPath(), m_allowSlowRead);
    else
        m_infoPane->setPhoto({}, false);
}

void PaneroImageViewer::finishDelete(const QString &path, bool removed, bool remember)
{
    if (removed && remember) {
        const int row = m_session->paths().indexOf(path);
        m_trashed.append({path, row > 0 ? m_session->paths().at(row - 1) : QString()});
    }
    applyRemoval(m_session->finishDelete(path, removed));
}

void PaneroImageViewer::applyRemoval(PaneroFileSession::DeleteOutcome outcome)
{
    switch (outcome) {
    case PaneroFileSession::DeleteOutcome::Ignored:
        return;
    case PaneroFileSession::DeleteOutcome::Kept:
        updateFileActions();
        return;
    case PaneroFileSession::DeleteOutcome::Emptied:
        close();
        return;
    case PaneroFileSession::DeleteOutcome::CurrentRemoved:
        endEdit(); // (its steps belong to the photo that is gone)
        m_strip->setKeys(m_session->paths());
        applyRatingFilter();
        m_strip->setMarks(m_session->marks());
        openPhoto(m_session->current());
        return;
    case PaneroFileSession::DeleteOutcome::Removed:
        m_strip->setKeys(m_session->paths());
        applyRatingFilter();
        m_strip->setMarks(m_session->marks());
        m_strip->setCurrentRow(m_session->current());
        updateFileActions();
        updateStatus();
        return;
    }
}

void PaneroImageViewer::restoreTrashed()
{
    // a closed viewer stays closed; its photos are back in the panel anyway
    if (!isVisible()) {
        m_trashed.clear();
        return;
    }
    int shown = -1;
    for (int i = m_trashed.size() - 1; i >= 0; --i) {
        const QString path = m_trashed.at(i).first;
        if (!QFileInfo::exists(path)) // still in the Trash (only local photos are trashed)
            continue;
        const QString before = m_trashed.at(i).second;
        const int beforeRow = before.isEmpty() ? -1 : m_session->paths().indexOf(before);
        shown = m_session->insertAt(beforeRow + 1, path);
        m_trashed.removeAt(i);
    }
    if (shown < 0)
        return;
    m_strip->setKeys(m_session->paths());
    applyRatingFilter();
    m_strip->setMarks(m_session->marks());
    // While a photo is edited, saved, printed or shown in a slideshow it stays: its edit must not
    // go onto the one that came back (5-11).
    if (m_editing || m_saving || m_printing || similarActive() || m_slideshow->isRunning()) {
        m_strip->setCurrentRow(m_session->current());
        updateFileActions();
        updateStatus();
    } else {
        openPhoto(shown);
    }
    m_notice->showMessage(i18n("Restored %1", QFileInfo(m_session->pathAt(shown)).fileName()));
}

void PaneroImageViewer::loadRemotePhoto()
{
    if (m_waiting)
        openPhoto(m_session->current(), true);
}

void PaneroImageViewer::toggleFullScreen()
{
    if (isFullScreen()) {
        stopSlideshow();
        setImmersive(false);
        if (m_wasMaximized)
            showMaximized();
        else
            showNormal();
        m_fullScreen->setText(i18n("Full Screen"));
        m_fullScreen->setIcon(paneroUniformIcon(PaneroToolIcons::icon(QStringLiteral("view-fullscreen"))));
        describe(m_fullScreen, i18n("Full screen"));
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: full screen off");
        return;
    }
    m_wasMaximized = isMaximized();
    showFullScreen();
    m_fullScreen->setText(i18n("Exit Full Screen"));
    m_fullScreen->setIcon(paneroUniformIcon(PaneroToolIcons::icon(QStringLiteral("view-restore"))));
    describe(m_fullScreen, i18n("Exit full screen"));
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: full screen on%s", m_editing ? " (editing)" : "");
    // Edit keeps its panel, bars and the status line in full screen; only
    // viewing hides them behind the floating controls.
    if (!m_editing)
        setImmersive(true);
}

void PaneroImageViewer::returnToPanero()
{
    if (m_session->current() < 0 || m_closingBehind)
        return;
    // Opened from a panel, closing returns to it with the photo selected;
    // opened from elsewhere, Panero shows the photo (and starts if needed).
    auto leave = [this]() {
        endEdit();
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: back to Panero");
        if (m_showInManager)
            Q_EMIT showInManager(m_session->currentPath(), m_session->marks());
        else
            Q_EMIT goingBack();
        closeBehind();
    };
    if (confirmLeave(leave))
        leave();
}

void PaneroImageViewer::closeBehind()
{
    if (!isActiveWindow()) {
        close();
        return;
    }
    m_closingBehind = true; // changeEvent() closes it
    QTimer::singleShot(600, this, [this]() {
        if (!m_closingBehind)
            return;
        m_closingBehind = false;
        close();
    });
}

void PaneroImageViewer::setImmersive(bool immersive)
{
    if (m_immersive == immersive)
        return;
    m_immersive = immersive;
    if (!immersive) {
        m_fullScreenControls->setActive(false);
        m_canvas->viewport()->setPalette(QPalette());
        m_canvas->viewport()->setBackgroundRole(QPalette::Window);
        m_strip->viewport()->setPalette(QPalette());
        m_strip->viewport()->setBackgroundRole(QPalette::Window);
        // While editing, the edit header stands in for the window's header.
        m_toolbar->setVisible(!(m_editing && m_editBar));
        statusBar()->show();
        {
            const QSignalBlocker quiet(m_stripToggle);
            m_stripToggle->setChecked(viewerSettings().readEntry("Show Thumbnails", true));
        }
        m_stripHandle->setPalette(QPalette());
        m_strip->setPalette(QPalette());
        placeStrip();
        m_stripHandle->hide();
        updateStrip();
        m_notice->setBottomMargin(0);
        return;
    }
    m_toolbar->hide();
    statusBar()->hide();
    // A shown strip sits below the photo, which fits the space above it, with
    // the chevron above it as in the window (owner, 0.3.0~dev.2/3 tests); it
    // stays while the other controls hide.
    placeStrip();
    // Full screen is black in both themes (Q7).
    QPalette black = m_canvas->viewport()->palette();
    black.setColor(QPalette::Window, Qt::black);
    m_canvas->viewport()->setPalette(black);
    m_strip->viewport()->setPalette(black);
    m_stripHandle->setPalette(black);
    m_strip->setPalette(black);
    m_fullScreenControls->setActive(true);
    setBarExpanded(m_barExpanded);
    m_fullScreenControls->showControls(true);
    updateStrip();
}

QList<QWidget *> PaneroImageViewer::floatingControls() const
{
    return {m_fullScreenTitle, m_fullScreenBar, m_fullScreenPrevious, m_fullScreenNext, m_fullScreenStripPanel, m_slideshowBar};
}

void PaneroImageViewer::placeStrip()
{
    auto *layout = static_cast<QVBoxLayout *>(centralWidget()->layout());
    const bool docked = !m_immersive || m_fullScreenStrip;
    const bool inLayout = layout->indexOf(m_strip) >= 0;
    if (docked && !inLayout)
        layout->addWidget(m_strip);
    else if (!docked && inLayout)
        layout->removeWidget(m_strip);
}

void PaneroImageViewer::updateStrip()
{
    if (m_immersive) {
        const QSignalBlocker quiet(m_stripToggle);
        m_stripToggle->setChecked(m_fullScreenStrip);
        m_stripHandle->setVisible(m_fullScreenStrip);
        if (m_fullScreenStripPanel)
            m_fullScreenStripPanel->setVisible(m_fullScreenControls->controlsShown() && !m_fullScreenStrip);
    }
    // Print mode chooses its photos in the strip (D-052).
    const bool wanted = m_printing || (m_immersive ? m_fullScreenStrip : m_stripToggle->isChecked());
    m_strip->setVisible(wanted);
    const bool shown = m_stripToggle->isChecked();
    m_stripToggle->setToolTip(shown ? i18n("Hide photo strip (Ctrl+Shift+F)") : i18n("Show photo strip (Ctrl+Shift+F)"));
    m_stripToggle->setAccessibleName(shown ? i18n("Hide Photo Strip") : i18n("Show Photo Strip"));
    if (m_fullScreenStripToggle) {
        m_fullScreenStripToggle->setIcon(chevronIcon(!m_fullScreenStrip));
        m_fullScreenStripToggle->setToolTip(m_fullScreenStrip ? i18n("Hide photo strip (Ctrl+Shift+F)") : i18n("Show photo strip (Ctrl+Shift+F)"));
        m_fullScreenStripToggle->setAccessibleName(m_fullScreenStrip ? i18n("Hide Photo Strip") : i18n("Show Photo Strip"));
    }
    if (m_immersive)
        positionFullScreenControls();
}

void PaneroImageViewer::startSlideshow()
{
    if (m_slideshow->isRunning() || m_editing || m_printing || m_session->count() < 2 || m_session->current() < 0) {
        updateSlideshowBar();
        return;
    }
    // The marked photos in the window's order when two or more are marked.
    QStringList photos;
    if (m_session->marks().size() >= 2) {
        for (const QString &path : m_session->paths())
            if (m_session->marks().contains(path))
                photos.append(path);
    }
    if (photos.size() < 2) {
        photos.clear();
        for (const QString &path : m_session->paths())
            if (passesFilter(path))
                photos.append(path);
    }
    if (photos.size() < 2) {
        m_notice->showMessage(i18n("A slideshow needs two photos or more."));
        updateSlideshowBar();
        return;
    }
    // From the photo shown, or the first of the show after it.
    QString first = m_session->currentPath();
    for (int i = 1; !photos.contains(first) && i < m_session->count(); ++i)
        first = m_session->pathAt((m_session->current() + i) % m_session->count());
    m_slideshowFullScreen = !isFullScreen();
    const auto config = viewerSettings();
    m_slideshow->setInterval(config.readEntry("Slideshow Interval", 5));
    m_slideshow->setShuffled(config.readEntry("Slideshow Shuffle", false), first);
    m_slideshow->setVideoLength(config.readEntry("Slideshow Videos", QString()) == QLatin1String("first10")
                                    ? PaneroSlideshow::VideoLength::First10
                                    : PaneroSlideshow::VideoLength::Whole);
    bool videos = false;
    for (const QString &path : qAsConst(photos))
        videos = videos || (isVideoName(path) && !supportsPath(path));
    for (QToolButton *button : m_slideshowBar->findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (button->defaultAction() == m_slideshowVideos)
            button->setVisible(videos);
    }
    m_slideshow->start(photos, first);
    if (m_slideshowFullScreen)
        toggleFullScreen();
    if (first == m_session->currentPath() && m_videoOpen && m_videoView) {
        // the show starts on the video that is open: it plays from where it is, as the ones
        // after it do from their beginning (choosePhoto() does nothing for the photo shown)
        m_slideshow->setOnVideo(true);
        if (m_videoEnded) {
            m_videoEnded = false;
            m_videoView->seek(0, true);
        }
        m_videoView->setPaused(false);
    }
    choosePhoto(m_session->paths().indexOf(first));
    m_fullScreenControls->showControls(true);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        QTimer::singleShot(500, m_slideshowBar, [this]() {
            auto centre = [this](QWidget *widget) {
                const QPoint point = widget->mapToGlobal(widget->rect().center());
                return QStringLiteral("%1,%2").arg(point.x()).arg(point.y());
            };
            QStringList parts;
            const auto buttons = m_slideshowBar->findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly);
            for (QToolButton *button : buttons)
                parts << button->defaultAction()->objectName() + QLatin1Char('=') + centre(button);
            const auto chips = m_slideshowInterval->findChildren<QAbstractButton *>();
            for (int i = 0; i < chips.size(); ++i)
                parts << QStringLiteral("%1s=").arg(PaneroSlideshow::intervals().value(i)) + centre(chips.at(i));
            qInfo("ui: slideshow bar %s", qPrintable(parts.join(QLatin1Char(' '))));
        });
    }
}

void PaneroImageViewer::setSlideshowPaused(bool paused)
{
    m_slideshow->setPaused(paused);
    if (!m_slideshow->isOnVideo() || !m_videoView || !m_videoOpen)
        return;
    if (!paused && m_videoEnded)
        m_slideshow->videoEnded(); // it ended while the show was paused
    else
        m_videoView->setPaused(paused);
}

void PaneroImageViewer::stopSlideshow()
{
    if (!m_slideshow->isRunning())
        return;
    m_slideshow->stop();
}

void PaneroImageViewer::setupSlideshow()
{
    // The slideshow's bar (PH-6), centred above the strip's chevron.
    m_slideshowBar = new PaneroFloatingPanel(centralWidget());
    auto *layout = new QHBoxLayout(m_slideshowBar);
    layout->setContentsMargins(8, 4, 8, 4);
    layout->setSpacing(2);
    m_slideshowPause = new QAction(this);
    m_slideshowPause->setObjectName(QStringLiteral("pause"));
    m_slideshowShuffle = new QAction(PaneroToolIcons::icon(QStringLiteral("media-playlist-shuffle")), i18n("Random Order"), this);
    m_slideshowShuffle->setObjectName(QStringLiteral("shuffle"));
    m_slideshowShuffle->setCheckable(true);
    m_slideshowShuffle->setToolTip(i18n("Show the photos in a random order"));
    m_slideshowStop = new QAction(PaneroToolIcons::icon(QStringLiteral("media-playback-stop")), i18n("End Slideshow"), this);
    m_slideshowStop->setObjectName(QStringLiteral("stop"));
    m_slideshowStop->setToolTip(i18n("End the slideshow (Esc)"));
    layout->addWidget(new PaneroFlatButton(m_slideshowPause, m_slideshowBar));
    layout->addSpacing(6);
    m_slideshowInterval = new PaneroSegmented(m_slideshowBar);
    for (int seconds : PaneroSlideshow::intervals())
        m_slideshowInterval->addOption(i18nc("@option:radio seconds per photo", "%1 s", seconds),
                                       i18np("The next photo after %1 second", "The next photo after %1 seconds", seconds));
    layout->addWidget(m_slideshowInterval);
    layout->addSpacing(6);
    // how long videos play (TOOLS-SPEC §3.3): a menu, shown when the show has videos
    m_slideshowVideos = new QAction(PaneroToolIcons::icon(QStringLiteral("panero-video")), i18n("Videos"), this);
    m_slideshowVideos->setObjectName(QStringLiteral("videos"));
    m_slideshowVideos->setToolTip(i18n("How long videos play in the slideshow"));
    auto *videosMenu = new QMenu(this);
    auto *videoLengths = new QActionGroup(videosMenu);
    m_slideshowVideosWhole = videosMenu->addAction(i18n("Play Videos to the End"));
    m_slideshowVideosFirst = videosMenu->addAction(i18n("Play the First 10 Seconds"));
    for (QAction *length : {m_slideshowVideosWhole, m_slideshowVideosFirst}) {
        length->setCheckable(true);
        videoLengths->addAction(length);
    }
    m_slideshowVideos->setMenu(videosMenu);
    auto *videosButton = new PaneroFlatButton(m_slideshowVideos, m_slideshowBar);
    videosButton->setPopupMode(QToolButton::InstantPopup);
    videosButton->setObjectName(QStringLiteral("paneroSlideshowVideos"));
    layout->addWidget(videosButton);
    layout->addWidget(new PaneroFlatButton(m_slideshowShuffle, m_slideshowBar));
    layout->addWidget(new PaneroFlatButton(m_slideshowStop, m_slideshowBar));
    KAcceleratorManager::setNoAccel(m_slideshowBar);
    connect(videoLengths, &QActionGroup::triggered, this, [this](QAction *length) {
        const bool first = length == m_slideshowVideosFirst;
        m_slideshow->setVideoLength(first ? PaneroSlideshow::VideoLength::First10 : PaneroSlideshow::VideoLength::Whole);
        auto config = viewerSettings();
        config.writeEntry("Slideshow Videos", first ? QStringLiteral("first10") : QStringLiteral("whole"));
        config.sync();
    });

    connect(m_slideshowPause, &QAction::triggered, this, [this]() { setSlideshowPaused(!m_slideshow->isPaused()); });
    connect(m_slideshowInterval, &PaneroSegmented::currentChanged, this, [this](int index) {
        const int seconds = PaneroSlideshow::intervals().value(index, 5);
        m_slideshow->setInterval(seconds);
        auto config = viewerSettings();
        config.writeEntry("Slideshow Interval", seconds);
        config.sync();
    });
    connect(m_slideshowShuffle, &QAction::toggled, this, [this](bool shuffled) {
        m_slideshow->setShuffled(shuffled, m_session->currentPath());
        auto config = viewerSettings();
        config.writeEntry("Slideshow Shuffle", shuffled);
        config.sync();
    });
    // The end button returns to the window when the show began there; Esc
    // always leaves full screen.
    connect(m_slideshowStop, &QAction::triggered, this, [this]() {
        const bool leave = m_slideshowFullScreen;
        stopSlideshow();
        if (leave && isFullScreen())
            toggleFullScreen();
    });
    connect(m_slideshow, &PaneroSlideshow::changed, this, &PaneroImageViewer::updateSlideshowBar);
    connect(m_slideshow, &PaneroSlideshow::advance, this, [this]() {
        const int row = m_session->paths().indexOf(neighbourPath(1));
        if (row < 0) {
            stopSlideshow(); // nothing left to show
            return;
        }
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: slideshow next %s", qPrintable(QFileInfo(m_session->pathAt(row)).fileName()));
        choosePhoto(row);
    });
    updateSlideshowBar();
}

void PaneroImageViewer::updateSlideshowBar()
{
    const bool running = m_slideshow->isRunning();
    const bool paused = m_slideshow->isPaused();
    m_slideshowAction->setChecked(running);
    m_slideshowPause->setIcon(PaneroToolIcons::icon(paused ? QStringLiteral("media-playback-start") : QStringLiteral("media-playback-pause")));
    m_slideshowPause->setText(paused ? i18n("Play") : i18n("Pause"));
    m_slideshowPause->setToolTip(paused ? i18n("Play (Space)") : i18n("Pause (Space)"));
    {
        const QSignalBlocker quiet(m_slideshowInterval);
        m_slideshowInterval->setCurrent(PaneroSlideshow::intervals().indexOf(m_slideshow->interval()));
    }
    {
        const QSignalBlocker quiet(m_slideshowShuffle);
        m_slideshowShuffle->setChecked(m_slideshow->isShuffled());
    }
    (m_slideshow->videoLength() == PaneroSlideshow::VideoLength::First10 ? m_slideshowVideosFirst : m_slideshowVideosWhole)->setChecked(true);
    if (!running)
        m_slideshowBar->hide();
    else if (m_immersive && m_fullScreenControls && m_fullScreenControls->controlsShown())
        m_slideshowBar->show();
    if (m_immersive)
        positionFullScreenControls();
}

QString PaneroImageViewer::neighbourPath(int direction) const
{
    if (m_slideshow->isRunning())
        return m_slideshow->step(m_session->currentPath(), direction, m_session->paths());
    return m_session->pathAt(m_session->current() + direction);
}

void PaneroImageViewer::toggleFullScreenStrip()
{
    m_fullScreenStrip = !m_fullScreenStrip;
    auto config = viewerSettings();
    config.writeEntry("Full Screen Thumbnails", m_fullScreenStrip);
    config.sync();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: full screen strip %s", m_fullScreenStrip ? "shown" : "hidden");
    placeStrip();
    m_fullScreenControls->showControls(true);
    updateStrip();
}

void PaneroImageViewer::setupFullScreen()
{
    QWidget *area = centralWidget();
    m_fullScreenTitle = new PaneroFloatingPanel(area);
    auto *titleLayout = new QHBoxLayout(m_fullScreenTitle);
    titleLayout->setContentsMargins(14, 8, 14, 8);
    m_fullScreenName = new QLabel(m_fullScreenTitle);
    m_fullScreenName->setTextFormat(Qt::PlainText);
    titleLayout->addWidget(m_fullScreenName);

    // A few commands; the chevron on the left shows all of the header's
    // and the bar grows to the left (owner, V3.1 test).
    m_fullScreenBar = new PaneroFloatingPanel(area);
    auto *barLayout = new QHBoxLayout(m_fullScreenBar);
    barLayout->setContentsMargins(6, 4, 8, 4);
    barLayout->setSpacing(2);
    m_fullScreenExpand = new PaneroFlatButton(nullptr, m_fullScreenBar, 16);
    connect(m_fullScreenExpand, &QToolButton::clicked, this, [this]() {
        setBarExpanded(!m_barExpanded);
        auto config = viewerSettings();
        config.writeEntry("Full Screen Bar Expanded", m_barExpanded);
        config.sync();
    });
    barLayout->addWidget(m_fullScreenExpand);
    m_fullScreenMore = new QWidget(m_fullScreenBar);
    auto *moreLayout = new QHBoxLayout(m_fullScreenMore);
    moreLayout->setContentsMargins(0, 0, 0, 0);
    moreLayout->setSpacing(2);
    barLayout->addWidget(m_fullScreenMore);
    m_fullScreenBasic = new QWidget(m_fullScreenBar);
    auto *basicLayout = new QHBoxLayout(m_fullScreenBasic);
    basicLayout->setContentsMargins(0, 0, 0, 0);
    basicLayout->setSpacing(2);
    basicLayout->addWidget(new PaneroZoomGroup(m_zoomOut, createZoomButton(m_fullScreenBasic), m_zoomIn, m_fullScreenBasic));
    basicLayout->addSpacing(6);
    basicLayout->addWidget(new PaneroFlatButton(m_rotateLeft, m_fullScreenBasic));
    basicLayout->addWidget(new PaneroFlatButton(m_rotateRight, m_fullScreenBasic));
    basicLayout->addSpacing(6);
    basicLayout->addWidget(new PaneroFlatButton(m_fullScreen, m_fullScreenBasic));
    barLayout->addWidget(m_fullScreenBasic);
    m_fullScreenMore->hide();

    // Round arrows; the hover is a circle, not a box (owner, V3.1 test).
    auto arrow = [area](QAction *action) {
        auto *panel = new PaneroFloatingPanel(area, 24);
        auto *panelLayout = new QHBoxLayout(panel);
        panelLayout->setContentsMargins(0, 0, 0, 0);
        auto *button = new PaneroFlatButton(action, panel, 28, 24);
        button->setFixedSize(48, 48);
        panelLayout->addWidget(button);
        return panel;
    };
    m_fullScreenPrevious = arrow(m_previous);
    m_fullScreenNext = arrow(m_next);

    // The strip's chevron, centred at the bottom as in the window.
    m_fullScreenStripPanel = new PaneroFloatingPanel(area, 12);
    auto *stripLayout = new QHBoxLayout(m_fullScreenStripPanel);
    stripLayout->setContentsMargins(0, 0, 0, 0);
    m_fullScreenStripToggle = new PaneroFlatButton(nullptr, m_fullScreenStripPanel, 16, 12);
    m_fullScreenStripToggle->setFixedSize(56, 24);
    connect(m_fullScreenStripToggle, &QToolButton::clicked, this, &PaneroImageViewer::toggleFullScreenStrip);
    stripLayout->addWidget(m_fullScreenStripToggle);

    setupSlideshow();

    KAcceleratorManager::setNoAccel(m_fullScreenBar);
    for (QWidget *control : floatingControls())
        control->hide();

    // Controls and the cursor hide after 2 s without mouse movement (M4).
    m_fullScreenControls = new PaneroFullScreen(m_canvas->viewport(), this);
    m_fullScreenControls->setControls(floatingControls());
    m_fullScreenControls->keepShownOver(m_strip);
    connect(m_fullScreenControls, &PaneroFullScreen::controlsShownChanged, this, [this](bool shown) {
        // With the strip shown, its own chevron bar stands in for this one.
        m_fullScreenStripPanel->setVisible(shown && !m_fullScreenStrip);
        m_slideshowBar->setVisible(shown && m_slideshow->isRunning());
        if (shown)
            positionFullScreenControls();
        else
            m_notice->setBottomMargin(0);
    });
    m_canvas->viewport()->installEventFilter(this);
}

void PaneroImageViewer::setBarExpanded(bool expanded)
{
    m_barExpanded = expanded;
    if (expanded)
        buildFullScreenCommands();
    m_fullScreenMore->setVisible(expanded);
    m_fullScreenBasic->setVisible(!expanded);
    m_fullScreenExpand->setIcon(expanded ? PaneroToolIcons::icon(QStringLiteral("pan-end-symbolic"))
                                         : PaneroToolIcons::icon(QStringLiteral("pan-start-symbolic")));
    m_fullScreenExpand->setToolTip(expanded ? i18n("Show fewer commands") : i18n("Show all commands"));
    m_fullScreenExpand->setAccessibleName(m_fullScreenExpand->toolTip());
    if (m_immersive) {
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: full screen bar %s", expanded ? "expanded" : "collapsed");
        m_fullScreenBar->layout()->activate();
        positionFullScreenControls();
    }
}

void PaneroImageViewer::buildFullScreenCommands()
{
    // The header's commands in the user's order, rebuilt on each expansion.
    QLayout *layout = m_fullScreenMore->layout();
    while (QLayoutItem *item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    auto *row = static_cast<QHBoxLayout *>(layout);
    bool haveFullScreen = false;
    for (QAction *command : m_toolbar->visibleCommands()) {
        if (!command) {
            row->addSpacing(6);
            continue;
        }
        const QString id = command->objectName();
        if (id == QLatin1String("zoom"))
            row->addWidget(new PaneroZoomGroup(m_zoomOut, createZoomButton(m_fullScreenMore), m_zoomIn, m_fullScreenMore));
        else if (id == QLatin1String("edit")) {
            auto *edit = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, m_fullScreenMore);
            edit->setDefaultAction(m_edit);
            edit->setIconSize(QSize(20, 20));
            row->addWidget(edit);
        }
        else {
            // Rating and Print open their menu, as in the header
            const auto *own = qobject_cast<QToolButton *>(m_toolbar->widgetFor(command));
            QMenu *menu = own ? own->menu() : nullptr;
            auto *button = new PaneroFlatButton(menu ? own->defaultAction() : command, m_fullScreenMore);
            if (menu) {
                button->setMenu(menu);
                button->setPopupMode(QToolButton::InstantPopup);
            }
            row->addWidget(button);
        }
        haveFullScreen = haveFullScreen || command == m_fullScreen;
    }
    if (!haveFullScreen) {
        row->addSpacing(6);
        row->addWidget(new PaneroFlatButton(m_fullScreen, m_fullScreenMore));
    }
    updateZoomButtons();
}

void PaneroImageViewer::positionFullScreenControls()
{
    const QRect area = m_pages->geometry();
    const int margin = 16;
    m_fullScreenBar->adjustSize();
    m_fullScreenBar->move(area.right() - m_fullScreenBar->width() - margin, area.top() + margin);
    m_fullScreenTitle->adjustSize();
    // The expanded bar may need the top-left corner; the name moves below it.
    int titleTop = area.top() + margin;
    if (area.left() + margin + m_fullScreenTitle->width() + margin > m_fullScreenBar->x())
        titleTop = m_fullScreenBar->geometry().bottom() + 8;
    m_fullScreenTitle->move(area.left() + margin, titleTop);
    // The photo area ends above a shown strip (placeStrip()).
    for (QWidget *arrow : {static_cast<QWidget *>(m_fullScreenPrevious), static_cast<QWidget *>(m_fullScreenNext)}) {
        arrow->adjustSize();
        const int x = arrow == m_fullScreenPrevious ? area.left() + margin : area.right() - arrow->width() - margin;
        arrow->move(x, area.top() + (area.height() - arrow->height()) / 2);
    }
    m_fullScreenStripPanel->adjustSize();
    m_fullScreenStripPanel->move(area.center().x() - m_fullScreenStripPanel->width() / 2,
                                 area.bottom() - m_fullScreenStripPanel->height() - 8);
    // the slideshow's bar above the chevron
    m_slideshowBar->adjustSize();
    m_slideshowBar->move(area.center().x() - m_slideshowBar->width() / 2,
                         m_fullScreenStripPanel->y() - m_slideshowBar->height() - 8);
    m_notice->setBottomMargin(m_fullScreenStripPanel->height() + 8);
    for (QWidget *control : floatingControls())
        control->raise();
}

void PaneroImageViewer::createStatusLine()
{
    // The status line (owner, V3 test; K-6): the photo's name, then its
    // position, pixel size and the number of marked photos in a quieter
    // colour. Pages of a multi-page photo and the strip's toggle (K-3) are
    // on its right.
    m_statusLine = new PaneroStatusLine(this);
    setStatusBar(m_statusLine);
    m_statusName = m_statusLine->nameLabel();
    m_statusDetail = m_statusLine->factsLabel();
}

PaneroHeaderButton *PaneroImageViewer::createZoomButton(QWidget *parent)
{
    if (!m_zoomFit) {
        m_zoomFit = new QAction(PaneroToolIcons::icon(QStringLiteral("zoom-fit-best")), i18n("Fit to Window"), this);
        m_zoomFit->setShortcut(QKeySequence(Qt::Key_0));
        m_zoomActual = new QAction(i18n("Actual Size (100%)"), this);
        m_zoomActual->setShortcut(QKeySequence(Qt::Key_1));
        m_zoomDouble = new QAction(i18n("200%"), this);
        m_zoomIn = new QAction(PaneroToolIcons::icon(QStringLiteral("zoom-in")), i18n("Zoom In"), this);
        m_zoomIn->setShortcuts({QKeySequence(Qt::Key_Plus), QKeySequence(Qt::Key_Equal)});
        m_zoomOut = new QAction(PaneroToolIcons::icon(QStringLiteral("zoom-out")), i18n("Zoom Out"), this);
        m_zoomOut->setShortcut(QKeySequence(Qt::Key_Minus));
        addActions({m_zoomFit, m_zoomActual, m_zoomIn, m_zoomOut});
        connect(m_zoomFit, &QAction::triggered, m_canvas, &PaneroImageCanvas::setFit);
        connect(m_zoomActual, &QAction::triggered, m_canvas, &PaneroImageCanvas::setActualSize);
        connect(m_zoomDouble, &QAction::triggered, this, [this]() { m_canvas->setZoomPercent(200); });
        connect(m_zoomIn, &QAction::triggered, this, [this]() { m_canvas->zoomBy(1.25); });
        connect(m_zoomOut, &QAction::triggered, this, [this]() { m_canvas->zoomBy(0.8); });
    }
    // The zoom level is the button's text; with labels under icons a
    // magnifier sits above it (theme "fit" icons look like full screen).
    auto *button = new PaneroHeaderButton(PaneroHeaderButton::Kind::Menu, parent);
    button->setIcon(paneroUniformIcon(PaneroToolIcons::icon(QStringLiteral("system-search"))));
    button->setMinimumWidth(button->fontMetrics().horizontalAdvance(QStringLiteral("1600%")) + 34);
    button->setAccessibleName(i18n("Zoom"));
    KAcceleratorManager::setNoAccel(button);
    auto *menu = new QMenu(button);
    menu->addActions({m_zoomFit, m_zoomActual, m_zoomDouble});
    menu->addSeparator();
    menu->addActions({m_zoomIn, m_zoomOut});
    button->setMenu(menu);
    // One click switches between Fit and 100% (Q6). When both look the same,
    // the click opens the menu instead of doing nothing visible.
    connect(button, &QToolButton::clicked, this, [this, button]() {
        if (m_canvas->fitsAtActualSize())
            button->showMenu();
        else if (m_canvas->isFitted())
            m_canvas->setActualSize();
        else
            m_canvas->setFit();
    });
    // Full screen's expanded bar is rebuilt, and with it its zoom control:
    // the list holds guarded pointers and drops the deleted ones here.
    m_zoomButtons.removeAll(QPointer<QToolButton>());
    m_zoomButtons.append(button);
    return button;
}

void PaneroImageViewer::updateZoomButtons()
{
    const bool fitted = m_canvas->isFitted();
    const bool same = m_canvas->fitsAtActualSize();
    const QString text = fitted ? (same ? QStringLiteral("100%") : i18n("Fit")) : i18n("%1%", m_canvas->zoomPercent());
    const QString tip = same ? i18n("The whole photo is shown at its actual size. Click for more zoom levels.")
                             : (fitted ? i18n("Show at actual size (1)") : i18n("Fit to window (0)"));
    for (QToolButton *button : qAsConst(m_zoomButtons)) {
        if (!button)
            continue;
        button->setText(text);
        button->setToolTip(tip);
    }
}

void PaneroImageViewer::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (m_refineTimer)
        m_refineTimer->start();
    if (m_statusName)
        updateStatus();
}

void PaneroImageViewer::closeEvent(QCloseEvent *event)
{
    // A rotation or a rating being saved finishes first; the window closes after it.
    if (writingPhoto()) {
        m_closeAfterRotation = true;
        PaneroClosing::setLater(this, true);
        event->ignore();
        return;
    }
    if (m_saving) { // (when it could not be saved, it stays open)
        if (!m_afterSave)
            m_afterSave = [this]() { close(); };
        PaneroClosing::setLater(this, true);
        event->ignore();
        return;
    }
    if (!confirmLeave([this]() { close(); })) {
        PaneroClosing::setLater(this, m_saving);
        event->ignore();
        return;
    }
    // Printing or saving finishes first (Stop in the panel ends it).
    if (m_printMode && m_printMode->busy()) {
        event->ignore();
        return;
    }
    // Unsaved print work: shown again, then save, close without saving or
    // stay (D-054 C1).
    if (m_printMode && m_printMode->unsaved()) {
        if (!m_printing)
            beginPrint(m_printMode->kind() == PaneroPrintMode::Kind::Sheet, true);
        if (!m_printMode->confirmLeave([this]() { close(); })) {
            event->ignore();
            return;
        }
    }
    if (m_printing)
        endPrint();
    QMainWindow::closeEvent(event);
    if (event->isAccepted()) {
        m_unsaved->clear();
        stopVideo();
        saveWindowSize();
        Q_EMIT finished(m_session->paths(), m_session->current());
    }
}

// The owner's dev.3 note: Photos opens at the size it had when it was last
// closed, and maximized when it was closed maximized (also from full screen
// that was entered from a maximized window). Only the size: a Wayland window
// cannot choose its place.
void PaneroImageViewer::restoreWindowSize()
{
    const KConfigGroup settings(KSharedConfig::openConfig(), "Image Viewer");
    QSize size = settings.readEntry("Window Size", QSize(1000, 740));
    if (const QScreen *screen = QGuiApplication::primaryScreen())
        size = size.boundedTo(screen->availableGeometry().size());
    resize(size.expandedTo(QSize(480, 360)));
    if (settings.readEntry("Window Maximized", false))
        PaneroMaximized::ask(this);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: photos window opens %dx%d maximized=%d", width(), height(), isMaximized() ? 1 : 0);
}

void PaneroImageViewer::saveWindowSize()
{
    const bool maximized = isFullScreen() ? m_wasMaximized : PaneroMaximized::is(this);
    // a maximized or full-screen window keeps the size it has when it is restored
    QSize size = (isMaximized() || isFullScreen()) ? normalGeometry().size() : this->size();
    KConfigGroup settings(KSharedConfig::openConfig(), "Image Viewer");
    if (size.width() >= 200 && size.height() >= 150)
        settings.writeEntry("Window Size", size);
    else
        size = settings.readEntry("Window Size", QSize(1000, 740));
    settings.writeEntry("Window Maximized", maximized);
    settings.sync();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: photos window closes %dx%d maximized=%d", size.width(), size.height(), maximized ? 1 : 0);
}

void PaneroImageViewer::showPhotoMenu(const QPoint &globalPosition)
{
    if (m_session->current() < 0 || m_pages->currentWidget() != m_canvas)
        return;
    QMenu menu(this);
    KAcceleratorManager::setNoAccel(&menu);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        // where Paste Edit to Marked Photos is, for the window tests
        QPointer<QMenu> shown(&menu);
        QTimer::singleShot(250, this, [this, shown]() {
            if (shown && shown->isVisible() && shown->actions().contains(m_pasteMarked)) {
                const QPoint at = shown->mapToGlobal(shown->actionGeometry(m_pasteMarked).center());
                qInfo("ui: photo menu paste marked=%d,%d %s", at.x(), at.y(), m_pasteMarked->isEnabled() ? "on" : "off");
            }
            if (shown && shown->isVisible() && shown->actions().contains(m_similarAction)) {
                const QPoint at = shown->mapToGlobal(shown->actionGeometry(m_similarAction).center());
                qInfo("ui: photo menu similar=%d,%d %s", at.x(), at.y(), m_similarAction->isEnabled() ? "on" : "off");
            }
        });
    }
    if (!m_canvas->fitsAtActualSize())
        menu.addAction(m_canvas->isFitted() ? m_zoomActual : m_zoomFit);
    if (m_editing) {
        menu.addSeparator();
        menu.addActions({m_undoEdit, m_redoEdit});
        if (m_previousEditSize.isValid()) {
            updatePasteMarked();
            menu.addActions({m_pasteEdit, m_pasteMarked});
        }
        menu.addSeparator();
        menu.addActions({m_rotateLeft, m_rotateRight});
        menu.addSeparator();
        menu.addActions({m_saveEdit, m_edit});
        menu.exec(globalPosition);
        return;
    }
    menu.addActions({m_rotateLeft, m_rotateRight, m_edit});
    // after an edit was saved (PH-9)
    if (m_previousEditSize.isValid()) {
        updatePasteMarked();
        menu.addAction(m_pasteMarked);
    }
    menu.addActions({m_similarAction, m_fullScreen});
    menu.addSeparator();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: photo menu shown");
    // Open With, as in the file manager (the viewer itself is left out).
#ifdef Q_OS_WIN
    const QUrl shown = QUrl::fromLocalFile(m_session->currentPath());
    connect(menu.addAction(QIcon::fromTheme(QStringLiteral("document-open")), i18n("Open With…")), &QAction::triggered, this,
            [this, shown]() { PaneroWinOpen::openWith({shown}, this); });
#else
    KFileItemActions openWith(&menu);
    openWith.setParentWidget(this);
    openWith.setItemListProperties(KFileItemListProperties(KFileItemList{KFileItem(QUrl::fromLocalFile(m_session->currentPath()))}));
    openWith.insertOpenWithActionsTo(nullptr, &menu, QStringList{QLatin1String(viewerDesktopId)});
#endif
    if (m_showInManager)
        menu.addAction(m_showInManager);
    menu.addSeparator();
    menu.addActions({m_print, m_photoSheet});
    menu.addSeparator();
    menu.addActions({m_copyImage, m_copyPath});
    if (m_undo && m_undo->isEnabled()) {
        menu.addSeparator();
        menu.addAction(m_undo);
    }
    menu.addSeparator();
    menu.addActions({m_delete, m_info});
    menu.exec(globalPosition);
}

void PaneroImageViewer::beginPrint(bool sheet, bool resume, bool pdf)
{
    if (m_editing || m_saving || m_session->current() < 0)
        return;
    if (m_videoView && m_videoOpen)
        m_videoView->setPaused(true);
    endSimilar();
    const auto kind = sheet ? PaneroPrintMode::Kind::Sheet : PaneroPrintMode::Kind::Print;
    if (m_printing) {
        // From Print to Photo Sheet (or to Create PDF) with the photos of the print.
        if ((m_printMode->kind() != kind || pdf) && !m_printMode->busy()) {
            QStringList paths;
            for (const QString &path : m_session->paths())
                if (m_printMode->isIncluded(path))
                    paths.append(path);
            m_printMode->begin(kind, paths, m_session->currentPath(), pdf);
            updatePrintStrip();
        }
        return;
    }
    if (!m_printMode) {
        m_printMode = new PaneroPrintMode(this);
        m_modes->addWidget(m_printMode->page());
        connect(m_printMode, &PaneroPrintMode::leaveRequested, this, &PaneroImageViewer::endPrint);
        connect(m_printMode, &PaneroPrintMode::includedChanged, this, &PaneroImageViewer::updatePrintStrip);
        connect(m_printMode, &PaneroPrintMode::showFilesRequested, this, &PaneroImageViewer::showInManager);
        connect(m_printMode, &PaneroPrintMode::photoRequested, this, [this](const QString &path) {
            const int row = m_session->paths().indexOf(path);
            if (row >= 0 && row != m_session->current()) {
                openPhoto(row);
                m_strip->setCurrentRow(row);
            }
        });
    }
    stopSlideshow();
    // The marked photos in the folder's order, or the photo shown.
    QStringList paths;
    for (const QString &path : m_session->paths())
        if (m_session->marks().contains(path))
            paths.append(path);
    if (paths.isEmpty())
        paths.append(m_session->currentPath());
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: viewer print %d kind=%s", int(paths.size()), sheet ? "sheet" : pdf ? "pdf" : "print");
    setImmersive(false);
    m_printing = true;
    setInfoAside(true);
    m_toolbar->hide();
    m_modes->setCurrentWidget(m_printMode->page());
    m_strip->show();
    setAcceptDrops(true);
    // The mode's keys (C, Enter) come before the window's shortcuts.
    qApp->installEventFilter(this);
    if (resume)
        m_printMode->resume();
    else
        m_printMode->begin(kind, paths, m_session->currentPath(), pdf);
    updatePrintStrip();
    updateFileActions();
}

void PaneroImageViewer::endPrint()
{
    if (!m_printing)
        return;
    m_printing = false;
    m_printMode->end();
    qApp->removeEventFilter(this);
    setAcceptDrops(false);
    m_modes->setCurrentWidget(m_pages);
    m_toolbar->show();
    setInfoAside(false);
    m_strip->setChooseMode(false);
    updateStrip();
    updateFileActions();
    if (isFullScreen())
        setImmersive(true);
}

void PaneroImageViewer::updatePrintStrip()
{
    if (m_printing)
        m_strip->setChooseMode(true, m_printMode->included(), m_printMode->copies(), m_printMode->cropped());
}

void PaneroImageViewer::addPrintPhotos(const QStringList &paths)
{
    QStringList photos;
    for (const QString &path : paths) {
        if (!supportsPath(path))
            continue;
        if (!m_session->paths().contains(path))
            m_session->insertAfter(m_session->current(), path);
        photos.append(path);
    }
    if (photos.isEmpty())
        return;
    m_strip->setKeys(m_session->paths());
    applyRatingFilter();
    m_strip->setCurrentRow(m_session->current());
    m_printMode->include(photos);
    updatePrintStrip();
    updateStatus();
}

void PaneroImageViewer::dragEnterEvent(QDragEnterEvent *event)
{
    if (!m_printing || !event->mimeData()->hasUrls()) {
        event->ignore();
        return;
    }
    const auto urls = event->mimeData()->urls();
    for (const QUrl &url : urls) {
        if (url.isLocalFile() && supportsPath(url.toLocalFile())) {
            event->acceptProposedAction();
            return;
        }
    }
    event->ignore();
}

void PaneroImageViewer::dropEvent(QDropEvent *event)
{
    if (!m_printing)
        return;
    QStringList paths;
    const auto urls = event->mimeData()->urls();
    for (const QUrl &url : urls)
        if (url.isLocalFile())
            paths.append(url.toLocalFile());
    event->acceptProposedAction();
    addPrintPhotos(paths);
}

void PaneroImageViewer::copyPath()
{
    if (m_session->current() < 0)
        return;
    QApplication::clipboard()->setText(QDir::toNativeSeparators(m_session->currentPath()));
    m_notice->showMessage(i18n("Path copied"));
}

void PaneroImageViewer::copyImage()
{
    if (m_session->current() < 0)
        return;
    // The whole photo at full size, decoded on a worker; with the file's
    // address, so pasting into a folder copies the file itself.
    const QString path = m_session->currentPath();
    const bool allowSlowRead = m_allowSlowRead;
    m_notice->showBusy(i18n("Copying the image…"));
    auto *watcher = new QFutureWatcher<PaneroImageFrame>(this);
    connect(watcher, &QFutureWatcher<PaneroImageFrame>::finished, this, [this, watcher, path]() {
        const PaneroImageFrame frame = watcher->result();
        watcher->deleteLater();
        if (frame.status != PaneroImageFrame::Status::Ready) {
            m_notice->showMessage(i18n("The image could not be copied."));
            return;
        }
        auto *data = new QMimeData;
        data->setImageData(frame.image);
        data->setUrls({QUrl::fromLocalFile(path)});
        QApplication::clipboard()->setMimeData(data);
        m_notice->showMessage(i18n("Image copied"));
    });
    watcher->setFuture(QtConcurrent::run([path, allowSlowRead]() { return PaneroImageDecoder::decode(path, QSize(), allowSlowRead); }));
}

void PaneroImageViewer::rotatePhoto(int quarterTurns)
{
    if (m_editing) {
        m_editor->rotate(quarterTurns);
        return;
    }
    const QString path = m_session->currentPath();
    if (!m_canEdit || m_saving || path.isEmpty() || m_session->deletePending() || m_pages->currentWidget() != m_canvas)
        return;
    if (!m_haveSource) {
        // How to rotate is known a moment after the photo opens; the turn waits.
        m_rotations.append({path, PaneroImageSave::Source(), quarterTurns});
        inspectSource();
        return;
    }
    if (!m_editSource.rotateInPlace) {
        // HEIC, AVIF, lossy WebP, RAW, read-only…: Edit with the turn staged,
        // saved as a copy (D-036 Q2).
        beginEdit(true);
        m_editor->rotate(quarterTurns);
        if (!m_editSource.rotateReason.isEmpty())
            m_notice->showMessage(m_editSource.rotateReason);
        return;
    }
    // Show the turn at once; the file is turned and saved on a worker.
    m_baseImage = m_baseImage.transformed(QTransform().rotate(90 * quarterTurns));
    if (quarterTurns % 2) {
        m_originalSize.transpose();
        m_loadedSize.transpose();
    }
    m_canvas->setImage(m_baseImage, m_originalSize);
    updateStatus();
    auto source = m_editSource;
    source.size = m_openedBytes;
    source.modified = m_openedModified;
    if (!m_rotations.isEmpty() && m_rotations.last().path == path && m_rotations.last().source.path == source.path)
        m_rotations.last().turns += quarterTurns;
    else
        m_rotations.append({path, source, quarterTurns});
    // the sharp photo is another one now: asked for again when it is written (finishRotation)
    m_requestedFull = false;
    m_refining = false;
    startNextRotation();
}

void PaneroImageViewer::startNextRotation()
{
    // A rating being written goes first (startNextRating()).
    while (!m_rotating && !m_ratingBusy && !m_rotations.isEmpty()) {
        const PendingRotation next = m_rotations.first();
        if (next.source.path.isEmpty())
            return; // waits for the photo's inspection
        if (next.turns % 4 == 0) {
            m_rotations.removeFirst();
            continue;
        }
        m_rotating = true;
        updateFileActions();
        m_notice->showBusy(i18n("Saving the rotated photo…"));
        m_rotateWatcher.setFuture(QtConcurrent::run([next]() { return PaneroImageRotate::rotate(next.source, next.turns); }));
    }
    if (!m_rotating)
        startNextRating(); // waited for the rotations; closes when asked and done
}

void PaneroImageViewer::finishRotation()
{
    const PendingRotation done = m_rotations.takeFirst();
    const PaneroImageRotate::Result result = m_rotateWatcher.result();
    m_rotating = false;
    const bool current = done.path == m_session->currentPath();
    if (!result.error.isEmpty()) {
        // Nothing was written; later turns of the same photo are dropped too.
        for (int i = m_rotations.size() - 1; i >= 0; --i) {
            if (m_rotations.at(i).path == done.path)
                m_rotations.removeAt(i);
        }
        m_notice->dismiss();
        if (current)
            reloadIfShowing(done.path);
        updateFileActions();
        PaneroMessage::error(this, i18n("“%1” could not be rotated", QFileInfo(done.path).fileName()) + QLatin1Char('\n') + result.error);
        startNextRotation();
        return;
    }
    for (PendingRotation &later : m_rotations) {
        if (later.path == done.path)
            later.source = result.after;
    }
    if (current) {
        m_editSource = result.after;
        m_haveSource = !result.after.path.isEmpty();
        m_openedBytes = result.after.size;
        m_openedModified = result.after.modified;
    }
    m_decoder.forget(done.path);
    m_strip->refreshKey(done.path);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: image rotated %s by %d (%d)", qPrintable(QFileInfo(done.path).fileName()), done.turns, int(result.applied));
    Q_EMIT photoRotated(done.path, done.turns, result.after);
    updateFileActions();
    if (current && !isTurning() && !m_currentVideo) {
        requestFullPhoto();
        refinePreview();
    }
    if (m_rotations.isEmpty()) {
        const QString text = i18n("Rotated and saved");
        if (m_undo)
            m_notice->showMessage(text, i18n("Undo"), [this]() { m_undo->trigger(); });
        else
            m_notice->showMessage(text);
    }
    startNextRotation();
}

void PaneroImageViewer::reloadIfShowing(const QString &path)
{
    m_decoder.forget(path);
    m_strip->refreshKey(path);
    if (path != m_session->currentPath() || m_editing || m_rotating)
        return;
    openPhoto(m_session->current(), m_allowSlowRead, m_page);
}

void PaneroImageViewer::photoChanged(const QString &path)
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (auto *viewer = qobject_cast<PaneroImageViewer *>(window))
            viewer->reloadIfShowing(path);
    }
}

void PaneroImageViewer::undoRotation(const PaneroImageSave::Source &after, int quarterTurns)
{
    auto *watcher = new QFutureWatcher<PaneroImageRotate::Result>(qApp);
    const QString path = after.path;
    connect(watcher, &QFutureWatcher<PaneroImageRotate::Result>::finished, qApp, [watcher, path]() {
        const auto result = watcher->result();
        watcher->deleteLater();
        if (!result.error.isEmpty()) {
            PaneroMessage::error(QApplication::activeWindow(), i18n("The rotation of “%1” could not be undone", QFileInfo(path).fileName()) + QLatin1Char('\n') + result.error);
            return;
        }
        photoChanged(path);
    });
    watcher->setFuture(QtConcurrent::run([after, quarterTurns]() { return PaneroImageRotate::rotate(after, -quarterTurns); }));
}

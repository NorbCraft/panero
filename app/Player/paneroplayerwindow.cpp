/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroplayerwindow.h"

#include "paneromediaprobe.h"
#include "paneromediasurface.h"
#include "panerompv.h"
#include "paneroplayertrim.h"

#include "../Dialogs/paneropopup.h"
#include "../FileSystem/paneroslowpaths.h"
#include "../ToolKit/paneroaccess.h"
#include "../ToolKit/paneroclosing.h"
#include "../ToolKit/panerofilechooser.h"
#include "../ToolKit/panerofullscreen.h"
#include "../ToolKit/paneroinhibit.h"
#include "../ToolKit/paneromediabar.h"
#include "../ToolKit/panerosafewriter.h"
#include "../ToolKit/panerosavepopup.h"
#include "../ToolKit/panerostartpage.h"
#include "../ToolKit/panerostrip.h"
#include "../ToolKit/panerotoolchrome.h"
#include "../ToolKit/panerotoolheader.h"
#include "../ToolKit/panerowinopen.h"
#include "../ToolKit/panerotoolicons.h"
#include "../Tools/panerotoolhost.h"

#include <KAcceleratorManager>
#include <KApplicationTrader>
#include <KConfigGroup>
#include <KFormat>
#include <KIO/ApplicationLauncherJob>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QImageReader>
#include <QImageWriter>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMimeDatabase>
#include <QMouseEvent>
#include <QScreen>
#include <QTemporaryFile>
#include <QThreadPool>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtConcurrent/QtConcurrentRun>

namespace
{
PaneroToolHost *s_host = nullptr;
constexpr int RecentLimit = 50;

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

KConfigGroup playerSettings()
{
    return KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("Player"));
}

QString fileName(const QString &path)
{
    return QFileInfo(path).fileName();
}

/// The workers that read media files: two, so a slow file does not hold up the strip.
QThreadPool *mediaPool()
{
    static QThreadPool *pool = []() {
        auto *created = new QThreadPool;
        created->setMaxThreadCount(2);
        return created;
    }();
    return pool;
}

/// The name filters of Open…: the usual audio and video files.
QStringList mediaFilters()
{
    QStringList filters;
    for (const char *suffix : {"mp4", "m4v", "mkv", "webm", "avi", "mov", "wmv", "flv", "mpg", "mpeg", "ts", "m2ts", "mts", "3gp", "ogv",
                               "mp3", "m4a", "aac", "flac", "ogg", "oga", "opus", "wav", "wma", "aiff", "aif", "ape", "mka", "wv"}) {
        filters << QStringLiteral("*.") + QLatin1String(suffix) << QStringLiteral("*.") + QString::fromLatin1(suffix).toUpper();
    }
    return filters;
}

/// A square thumbnail of the cell's size with the length on it (videos) or a cover (audio).
QImage cellImage(const QImage &frame, qint64 duration, bool video, int side, qreal ratio)
{
    return PaneroMediaBar::squareThumbnail(frame, video ? duration : 0, side, ratio);
}

/// The strip's thumbnails: a frame of each video with its length, or an audio file's cover.
class StripProvider : public PaneroStripProvider
{
public:
    void requestThumbnail(const QString &key, QObject *context, const std::function<void(const QImage &)> &done) override
    {
        // Reading a film on a cloud drive for its picture downloads much of it: the
        // placeholder stays there (as in Photos, D-047; review 7-5).
        if (PaneroSlowPaths::isSlowPath(key)) {
            done(QImage());
            return;
        }
        const qreal ratio = qApp->devicePixelRatio();
        const int side = PaneroStrip::cellSide();
        auto *watcher = new QFutureWatcher<QImage>(context);
        QObject::connect(watcher, &QFutureWatcher<QImage>::finished, context, [watcher, done]() {
            const QImage image = watcher->result();
            watcher->deleteLater();
            done(image);
        });
        watcher->setFuture(QtConcurrent::run(mediaPool(), [key, side, ratio]() {
            const PaneroMediaProvider::Probe probe = PaneroMediaProbe::probe(key, int(side * ratio * 2));
            return cellImage(probe.frame, probe.duration, probe.video, side, ratio);
        }));
    }
    QIcon placeholder(const QString &key) const override
    {
        return PaneroToolIcons::icon(PaneroMediaPlaylist::isAudio(key) ? QStringLiteral("panero-audio") : QStringLiteral("panero-video"));
    }
    QString toolTip(const QString &key) const override
    {
        return fileName(key);
    }
};

struct FrameWrite {
    QString staged;
    QString error;
};
}

PaneroPlayerWindow::PaneroPlayerWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName(QStringLiteral("paneroPlayerWindow"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.norbcraft.panero.player")));
    setWindowTitle(i18n("Panero Player"));
    resize(1180, 760);

    const KConfigGroup settings = playerSettings();
    const QString atEnd = settings.readEntry("At End", QStringLiteral("next"));
    m_atEnd = atEnd == QLatin1String("stop") ? AtEnd::Stop : atEnd == QLatin1String("repeat") ? AtEnd::Repeat : AtEnd::Next;
    m_subtitleScale = settings.readEntry("Subtitle Size", 1.0);

    m_player = new PaneroMpv(this);
    m_player->setPositionInterval(50);
    m_player->setVolume(settings.readEntry("Volume", 100));
    m_player->setSubtitleScale(m_subtitleScale);
    m_player->setRepeat(m_atEnd == AtEnd::Repeat);

    buildStage();
    buildControls();
    buildAudioPage();
    m_status = new PaneroStatusLine(this);
    setStatusBar(m_status);
    if (s_host)
        m_hostUndo = s_host->createUndoAction(this);
    buildHeader();
    buildKeys();

    connect(m_player, &PaneroMpv::changed, this, &PaneroPlayerWindow::updateState);
    connect(m_player, &PaneroMpv::tracksChanged, this, &PaneroPlayerWindow::updateTracks);
    connect(m_player, &PaneroMpv::fileChanged, this, [this](const QString &path) {
        m_skipping = false; // this one plays
        fileChanged(path);
    });
    connect(m_player, &PaneroMpv::ended, this, &PaneroPlayerWindow::ended);
    connect(m_player, &PaneroMpv::failed, this, &PaneroPlayerWindow::failed);
    connect(m_player, &PaneroMpv::started, this, [this](qint64 ms) {
        trace(QStringLiteral("first frame in %1 ms").arg(ms));
    });

    m_remember.setInterval(30 * 1000);
    connect(&m_remember, &QTimer::timeout, this, &PaneroPlayerWindow::rememberPosition);
    m_remember.start();
    m_clickTimer.setSingleShot(true);
    m_clickTimer.setInterval(QApplication::doubleClickInterval());
    connect(&m_clickTimer, &QTimer::timeout, this, &PaneroPlayerWindow::togglePause);

    if (!m_player->isValid()) {
        m_message->setText(i18n("Panero Player cannot start: libmpv is not working on this system."));
        m_message->show();
    }
    updateState();
}

PaneroPlayerWindow::~PaneroPlayerWindow()
{
    // the surface frees its render context before libmpv ends
    delete m_surface;
    m_surface = nullptr;
    delete m_player;
    m_player = nullptr;
}

void PaneroPlayerWindow::setHost(PaneroToolHost *host)
{
    s_host = host;
}

void PaneroPlayerWindow::trace(const QString &text) const
{
    if (tracing())
        qInfo("ui: player %s", qPrintable(text));
}

// ---- building -------------------------------------------------------------------------

void PaneroPlayerWindow::buildStage()
{
    auto *central = new QWidget(this);
    auto *column = new QVBoxLayout(central);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    m_column = column;

    // before a file is chosen (TOOLS-SPEC §1.5), in the window's colors instead of the black stage
    PaneroStartPage::Setup setup;
    setup.id = QStringLiteral("player");
    setup.title = i18n("Panero Player");
    setup.hint = i18n("Or select a video or an audio file in Panero and press F3.");
    setup.clearTip = i18n("Forget the recent files and the places they were left at; the files stay");
    setup.files = []() { return playerSettings().readEntry("Recent Files", QStringList()); };
    setup.icon = [](const QString &file) {
        return PaneroToolIcons::icon(PaneroMediaPlaylist::isAudio(file) ? QStringLiteral("panero-audio") : QStringLiteral("panero-video"));
    };
    m_startPage = new PaneroStartPage(setup, central);
    m_startPage->hide();
    column->addWidget(m_startPage, 1);
    connect(m_startPage, &PaneroStartPage::fileChosen, this, [this](const QString &file) {
        openFiles({file}, -1);
        m_surface->setFocus();
    });
    connect(m_startPage, &PaneroStartPage::clearRequested, this, [this]() {
        KConfigGroup settings = playerSettings();
        settings.deleteEntry("Recent Files");
        settings.deleteEntry("Chooser Folders");
        settings.sync();
        m_positions.clear();
    });

    m_stage = new QWidget(central);
    m_stage->setObjectName(QStringLiteral("playerStage"));
    QPalette black = m_stage->palette();
    black.setColor(QPalette::Window, Qt::black);
    m_stage->setPalette(black);
    m_stage->setAutoFillBackground(true);
    m_stage->installEventFilter(this);
    column->addWidget(m_stage, 1);

    m_surface = PaneroMediaSurface::create(m_player, PaneroMediaSurface::Kind::OpenGL, m_stage);
    m_surface->setFocusPolicy(Qt::StrongFocus);
    m_surface->installEventFilter(this);

    m_message = new QLabel(m_stage);
    m_message->setObjectName(QStringLiteral("playerMessage"));
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setMargin(40);
    QPalette light = m_message->palette();
    light.setColor(QPalette::WindowText, QColor(230, 230, 230));
    // opaque as the stage: the last frame of the file before must not show behind
    // "cannot be played" (found on the owner page's pictures, 2026-12-17)
    light.setColor(QPalette::Window, Qt::black);
    m_message->setPalette(light);
    m_message->setAutoFillBackground(true);
    m_message->hide();

    m_strip = new PaneroStrip(new StripProvider, {}, central);
    m_strip->setObjectName(QStringLiteral("playerStrip"));
    m_strip->setMarkable(false); // a list to play, nothing to mark (owner, 0.8.0~dev.2)
    m_strip->setFocusPolicy(Qt::NoFocus);
    m_strip->hide();
    connect(m_strip, &PaneroStrip::itemChosen, this, [this](int row) {
        if (row != m_list.index())
            play(row, -1);
    });
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        m_strip->installEventFilter(this); // where its items are, for the window tests
    column->addWidget(m_strip);
    setCentralWidget(central);
}

void PaneroPlayerWindow::buildControls()
{
    // D-057 M1: the controls float over the video, at the bottom in the middle
    m_controls = new PaneroFloatingPanel(m_stage, 14);
    m_controls->setObjectName(QStringLiteral("playerControls"));
    KAcceleratorManager::setNoAccel(m_controls);
    auto *row = new QHBoxLayout(m_controls);
    row->setContentsMargins(12, 6, 12, 6);
    row->setSpacing(4);
    m_bar = new PaneroMediaBar(m_controls);
    row->addWidget(m_bar);

    auto icon = [](const char *name) {
        return PaneroToolIcons::icon(QString::fromLatin1(name));
    };
    m_previous = new QAction(icon("panero-skip-back"), i18n("Previous File"), this);
    m_previous->setToolTip(i18n("Previous file (Page Up)"));
    m_previous->setShortcut(QKeySequence(Qt::Key_PageUp));
    connect(m_previous, &QAction::triggered, this, [this]() {
        step(-1);
    });
    m_next = new QAction(icon("panero-skip-forward"), i18n("Next File"), this);
    m_next->setToolTip(i18n("Next file (Page Down)"));
    m_next->setShortcut(QKeySequence(Qt::Key_PageDown));
    connect(m_next, &QAction::triggered, this, [this]() {
        step(1);
    });
    addActions({m_previous, m_next});
    // play/pause sits between previous and next (the mockup)
    m_bar->addLeading(new PaneroFlatButton(m_previous, m_bar));
    m_bar->addAfterPlay(new PaneroFlatButton(m_next, m_bar));
    m_bar->seekBar()->setTimeTips(false);

    m_subtitlesMenu = new QMenu(this);
    m_subtitles = new PaneroFlatButton(nullptr, m_bar);
    m_subtitles->setObjectName(QStringLiteral("playerSubtitles"));
    m_subtitles->setIcon(icon("panero-subtitles"));
    m_subtitles->setToolTip(i18n("Subtitles"));
    m_subtitles->setMenu(m_subtitlesMenu);
    m_subtitles->setPopupMode(QToolButton::InstantPopup);
    m_bar->addTrailing(m_subtitles);

    m_fullScreen = new QAction(icon("view-fullscreen"), i18n("Full Screen"), this);
    m_fullScreen->setCheckable(true);
    m_fullScreen->setToolTip(i18n("Full screen (F)"));
    m_fullScreen->setShortcuts({QKeySequence(Qt::Key_F), QKeySequence(Qt::Key_F11)});
    connect(m_fullScreen, &QAction::toggled, this, &PaneroPlayerWindow::setFullScreen);
    addAction(m_fullScreen);
    m_bar->addTrailing(new PaneroFlatButton(m_fullScreen, m_bar));

    m_moreMenu = new QMenu(this);
    auto *more = new PaneroFlatButton(nullptr, m_bar);
    more->setObjectName(QStringLiteral("playerMore"));
    more->setIcon(icon("panero-more"));
    more->setToolTip(i18n("More"));
    more->setMenu(m_moreMenu);
    more->setPopupMode(QToolButton::InstantPopup);
    m_bar->addTrailing(more);
    connect(m_moreMenu, &QMenu::aboutToShow, this, &PaneroPlayerWindow::updateTracks);

    connect(m_bar, &PaneroMediaBar::pauseRequested, this, [this](bool paused) {
        m_player->setPaused(paused);
    });
    connect(m_bar, &PaneroMediaBar::seekRequested, this, [this](qint64 ms, bool exact) {
        m_player->seek(ms, exact);
    });
    connect(m_bar, &PaneroMediaBar::muteRequested, m_player, &PaneroMpv::setMuted);
    connect(m_bar, &PaneroMediaBar::volumeStepRequested, this, &PaneroPlayerWindow::changeVolume);
    connect(m_bar->seekBar(), &PaneroSeekBar::hovered, this, &PaneroPlayerWindow::showPreview);
    connect(m_bar->seekBar(), &PaneroSeekBar::hoverEnded, this, [this]() {
        m_preview->hide();
    });

    // the seek bar's preview: a frame every few seconds, read on a worker
    m_preview = new QWidget(this, Qt::ToolTip | Qt::FramelessWindowHint);
    m_preview->setObjectName(QStringLiteral("playerPreview"));
    auto *previewColumn = new QVBoxLayout(m_preview);
    previewColumn->setContentsMargins(3, 3, 3, 3);
    previewColumn->setSpacing(2);
    m_previewImage = new QLabel(m_preview);
    m_previewImage->setFixedSize(160, 90);
    m_previewImage->setAlignment(Qt::AlignCenter);
    m_previewImage->setStyleSheet(QStringLiteral("background: black;"));
    m_previewTime = new QLabel(m_preview);
    m_previewTime->setAlignment(Qt::AlignCenter);
    previewColumn->addWidget(m_previewImage);
    previewColumn->addWidget(m_previewTime);

    m_autoHide = new PaneroFullScreen(m_surface, this);
    m_awake = new PaneroInhibit(PaneroInhibit::Idle, this);
    m_autoHide->setControls({m_controls});
    connect(m_autoHide, &PaneroFullScreen::controlsShownChanged, this, [this](bool shown) {
        if (!shown)
            m_preview->hide();
        updateSubtitlePlace();
    });

    m_notice = new PaneroNotice(m_stage, m_stage);
    KAcceleratorManager::setNoAccel(m_notice);
}

void PaneroPlayerWindow::buildAudioPage()
{
    // D-057 M3: the cover, the title, artist and album, and the folder as a list
    m_audioPage = new QWidget(m_stage);
    m_audioPage->setObjectName(QStringLiteral("playerAudioPage"));
    m_audioPage->setAutoFillBackground(true);
    m_audioPage->setBackgroundRole(QPalette::Base);
    auto *row = new QHBoxLayout(m_audioPage);
    row->setContentsMargins(40, 32, 40, 96); // the floating controls below
    row->setSpacing(32);

    auto *left = new QVBoxLayout;
    left->setSpacing(10);
    m_cover = new QLabel(m_audioPage);
    m_cover->setObjectName(QStringLiteral("playerCover"));
    m_cover->setFixedSize(300, 300);
    m_cover->setAlignment(Qt::AlignCenter);
    m_trackTitle = new QLabel(m_audioPage);
    m_trackTitle->setObjectName(QStringLiteral("playerTrackTitle"));
    m_trackTitle->setWordWrap(true);
    QFont big = m_trackTitle->font();
    big.setPointSizeF(big.pointSizeF() * 1.5);
    big.setWeight(QFont::DemiBold);
    m_trackTitle->setFont(big);
    m_trackTitle->setTextFormat(Qt::PlainText);
    m_trackDetails = new QLabel(m_audioPage);
    m_trackDetails->setObjectName(QStringLiteral("playerTrackDetails"));
    m_trackDetails->setWordWrap(true);
    m_trackDetails->setTextFormat(Qt::PlainText);
    m_trackDetails->setForegroundRole(QPalette::PlaceholderText);
    left->addWidget(m_cover);
    left->addWidget(m_trackTitle);
    left->addWidget(m_trackDetails);
    left->addStretch(1);
    row->addLayout(left);

    m_trackList = new QListWidget(m_audioPage);
    m_trackList->setObjectName(QStringLiteral("playerTrackList"));
    m_trackList->setFrameShape(QFrame::NoFrame);
    m_trackList->setFocusPolicy(Qt::NoFocus);
    m_trackList->setIconSize(QSize(32, 32));
    m_trackList->setUniformItemSizes(true);
    paneroThinScrollBars(m_trackList);
    connect(m_trackList, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (m_trackList->row(item) != m_list.index())
            play(m_trackList->row(item), -1);
    });
    row->addWidget(m_trackList, 1);
    m_audioPage->hide();
}

void PaneroPlayerWindow::buildHeader()
{
    using Group = PaneroToolHeader::Group;
    m_header = new PaneroToolHeader(i18n("Player"), QStringLiteral("Player Header"), this);
    m_header->setObjectName(QStringLiteral("playerToolbar"));
    m_header->setDefaultOrder({QStringLiteral("open"), QStringLiteral("previous"), QStringLiteral("next"), QStringLiteral("space"),
                               QStringLiteral("trim"), QStringLiteral("save-frame"), QStringLiteral("open-in"), QStringLiteral("info")});
    m_header->setOverflowOrder({QStringLiteral("info"), QStringLiteral("open-in"), QStringLiteral("save-frame"), QStringLiteral("previous"),
                                QStringLiteral("next"), QStringLiteral("open")});
    addToolBar(Qt::TopToolBarArea, m_header);
    auto icon = [](const char *name) {
        return PaneroToolIcons::icon(QString::fromLatin1(name));
    };

    m_open = m_header->addCommand(QStringLiteral("open"), Group::Navigate, icon("document-open"), i18n("Open…"));
    m_open->setIconText(i18n("Open"));
    m_open->setShortcut(QKeySequence::Open);
    m_open->setToolTip(i18n("Open a video or audio file (Ctrl+O)"));
    connect(m_open, &QAction::triggered, this, &PaneroPlayerWindow::chooseFile);
    m_startPage->setOpenAction(m_open);

    QAction *previous = m_header->addCommand(QStringLiteral("previous"), Group::Navigate, icon("go-previous"), i18n("Previous"));
    previous->setToolTip(m_previous->toolTip());
    connect(previous, &QAction::triggered, m_previous, &QAction::trigger);
    connect(m_previous, &QAction::changed, previous, [previous, this]() {
        previous->setEnabled(m_previous->isEnabled());
    });
    QAction *next = m_header->addCommand(QStringLiteral("next"), Group::Navigate, icon("go-next"), i18n("Next"));
    next->setToolTip(m_next->toolTip());
    connect(next, &QAction::triggered, m_next, &QAction::trigger);
    connect(m_next, &QAction::changed, next, [next, this]() {
        next->setEnabled(m_next->isEnabled());
    });

    m_header->addSpaceCommand();

    // Trim is the Player's mode, an accent button as Pages in PDF (the round 2 mockup "player")
    m_trimAction = new QAction(icon("edit-cut"), i18n("Trim"), this);
    m_trimAction->setToolTip(i18n("Keep a part of this video as a new file, without re-encoding"));
    m_trimAction->setEnabled(false);
    connect(m_trimAction, &QAction::triggered, this, &PaneroPlayerWindow::beginTrim);
    auto *trimButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Accent, m_header);
    trimButton->setObjectName(QStringLiteral("playerTrimButton"));
    trimButton->setDefaultAction(m_trimAction);
    trimButton->follow(m_header);
    m_header->addWidgetCommand(QStringLiteral("trim"), Group::Change, m_trimAction->icon(), i18n("Trim"), trimButton);
    if (tracing()) {
        QTimer::singleShot(1500, trimButton, [trimButton]() {
            const QPoint centre = trimButton->mapToGlobal(trimButton->rect().center());
            qInfo("ui: player header trim=%d,%d", centre.x(), centre.y());
        });
    }

    // Save Frame (TOOLS-SPEC §3.1): the frame shown, at the video's own size, as a photo
    m_saveFrameAction = new QAction(icon("panero-save-frame"), i18n("Save Frame"), this);
    auto *frameMenu = new QMenu(this);
    QAction *asJpeg = frameMenu->addAction(i18n("As a JPEG Photo…"));
    connect(asJpeg, &QAction::triggered, this, [this]() {
        saveFrame(QStringLiteral("jpg"));
    });
    QAction *asPng = frameMenu->addAction(i18n("As a PNG Image (Lossless)…"));
    connect(asPng, &QAction::triggered, this, [this]() {
        saveFrame(QStringLiteral("png"));
    });
    auto *frameButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Menu, m_header);
    frameButton->setObjectName(QStringLiteral("playerSaveFrame"));
    frameButton->setDefaultAction(m_saveFrameAction);
    frameButton->setMenu(frameMenu);
    frameButton->setPopupMode(QToolButton::InstantPopup);
    frameButton->follow(m_header);
    KAcceleratorManager::setNoAccel(frameButton);
    m_header->addWidgetCommand(QStringLiteral("save-frame"), Group::Output, m_saveFrameAction->icon(), i18n("Save Frame"), frameButton);
    if (tracing()) {
        QTimer::singleShot(1500, frameButton, [frameButton]() {
            const QPoint centre = frameButton->mapToGlobal(frameButton->rect().center());
            qInfo("ui: player header save-frame=%d,%d", centre.x(), centre.y());
        });
    }

    // Open In: the other programs for the file's type (HandBrake, Kdenlive … when installed)
    m_openInMenu = new QMenu(this);
    connect(m_openInMenu, &QMenu::aboutToShow, this, &PaneroPlayerWindow::fillOpenIn);
    m_openIn = new QAction(icon("panero-open-in"), i18n("Open In"), this);
    auto *openInButton = new PaneroHeaderButton(PaneroHeaderButton::Kind::Menu, m_header);
    openInButton->setObjectName(QStringLiteral("playerOpenIn"));
    openInButton->setDefaultAction(m_openIn);
    openInButton->setMenu(m_openInMenu);
    openInButton->setPopupMode(QToolButton::InstantPopup);
    openInButton->follow(m_header);
    KAcceleratorManager::setNoAccel(openInButton);
    m_header->addWidgetCommand(QStringLiteral("open-in"), Group::Output, m_openIn->icon(), i18n("Open In"), openInButton);
    if (tracing()) {
        QTimer::singleShot(1500, openInButton, [openInButton]() {
            const QPoint centre = openInButton->mapToGlobal(openInButton->rect().center());
            qInfo("ui: player header open-in=%d,%d", centre.x(), centre.y());
        });
    }

    m_info = m_header->addCommand(QStringLiteral("info"), Group::Details, icon("dialog-information"), i18n("Info"));
    m_info->setToolTip(i18n("About this file (I)"));
    m_info->setShortcut(QKeySequence(Qt::Key_I));
    connect(m_info, &QAction::triggered, this, &PaneroPlayerWindow::showInfo);
    m_header->restoreCommands();
}

void PaneroPlayerWindow::buildKeys()
{
    // TOOLS-SPEC §3.1: keys that exist on every keyboard layout; speed only in the menu
    auto key = [this](const QKeySequence &sequence, const std::function<void()> &run) {
        auto *action = new QAction(this);
        action->setShortcut(sequence);
        addAction(action);
        connect(action, &QAction::triggered, this, run);
    };
    key(QKeySequence(Qt::Key_Space), [this]() {
        togglePause();
    });
    key(QKeySequence(Qt::Key_Left), [this]() {
        m_player->seekBy(-5000);
    });
    key(QKeySequence(Qt::Key_Right), [this]() {
        m_player->seekBy(5000);
    });
    key(QKeySequence(Qt::SHIFT | Qt::Key_Left), [this]() {
        m_player->seekBy(-60000);
    });
    key(QKeySequence(Qt::SHIFT | Qt::Key_Right), [this]() {
        m_player->seekBy(60000);
    });
    key(QKeySequence(Qt::Key_Up), [this]() {
        changeVolume(5);
    });
    key(QKeySequence(Qt::Key_Down), [this]() {
        changeVolume(-5);
    });
    m_frameBack = new QAction(PaneroToolIcons::icon(QStringLiteral("panero-frame-back")), i18n("Previous Frame"), this);
    m_frameBack->setShortcut(QKeySequence(Qt::Key_Comma));
    m_frameBack->setShortcutVisibleInContextMenu(true);
    connect(m_frameBack, &QAction::triggered, this, [this]() {
        m_player->frameStep(false);
    });
    m_frameForward = new QAction(PaneroToolIcons::icon(QStringLiteral("panero-frame-forward")), i18n("Next Frame"), this);
    m_frameForward->setShortcut(QKeySequence(Qt::Key_Period));
    m_frameForward->setShortcutVisibleInContextMenu(true);
    connect(m_frameForward, &QAction::triggered, this, [this]() {
        m_player->frameStep(true);
    });
    addActions({m_frameBack, m_frameForward});
    key(QKeySequence(Qt::Key_M), [this]() {
        m_player->setMuted(!m_player->state().muted);
    });
    key(QKeySequence::Close, [this]() {
        close();
    });
    key(QKeySequence(Qt::Key_Escape), [this]() {
        if (trimming())
            m_trim->escape();
        else if (m_fullScreen->isChecked())
            m_fullScreen->setChecked(false);
    });
}

// ---- playing ----------------------------------------------------------------------------

void PaneroPlayerWindow::openFiles(const QStringList &paths, qint64 start, bool trim)
{
    if (trimming()) {
        // a clip being written keeps the window on its video
        if (m_trim->isSaving()) {
            m_notice->showMessage(i18n("A clip is being saved; open the next file when it is done."));
            return;
        }
        endTrim();
    }
    m_trimWhenLoaded = trim;
    m_skipping = false;
    // Nothing here reads the disk: a file on a slow or stopped (cloud) drive
    // must not hold the window (gui-cloud-freeze-test.sh). libmpv opens the
    // file on its own thread; the folder's list comes from a worker.
    const int generation = ++m_listGeneration;
    m_list = PaneroMediaPlaylist::named(paths);
    m_strip->setKeys(m_list.files());
    fillAudioPage();
    showStartPage(m_list.count() == 0);
    if (m_list.count() == 0)
        return;
    play(m_list.index(), start);
    KConfigGroup settings = playerSettings();
    QStringList recent = settings.readEntry("Recent Files", QStringList());
    recent.removeAll(m_current);
    recent.prepend(m_current);
    settings.writeEntry("Recent Files", recent.mid(0, RecentLimit));
    settings.sync();
    auto *watcher = new QFutureWatcher<PaneroMediaPlaylist>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation]() {
        watcher->deleteLater();
        if (generation == m_listGeneration)
            listRead(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run(mediaPool(), [paths]() {
        return PaneroMediaPlaylist(paths);
    }));
}

void PaneroPlayerWindow::showStartPage(bool on)
{
    m_startPage->setVisible(on);
    m_stage->setVisible(!on);
    // (with no file there is nothing to pause, to save or to tell about)
    for (QAction *action : {m_info, m_openIn, m_saveFrameAction, m_fullScreen})
        action->setEnabled(!on);
    if (on) {
        m_previous->setEnabled(false);
        m_next->setEnabled(false);
    }
}

void PaneroPlayerWindow::listRead(PaneroMediaPlaylist list)
{
    if (!list.select(m_current)) {
        // the file is not there (or is no file): say so instead of libmpv's reason
        trace(QStringLiteral("not found %1").arg(fileName(m_current)));
        m_message->setText(i18n("“%1” cannot be found.", fileName(m_current)));
        m_message->show();
        placeOverlays();
        return;
    }
    trace(QStringLiteral("list read %1 of %2").arg(list.index() + 1).arg(list.count()));
    if (list.files() == m_list.files())
        return;
    m_list = list;
    m_strip->setKeys(m_list.files());
    fillAudioPage();
    arrangeNext();
    fileChanged(m_current);
}

void PaneroPlayerWindow::play(int row, qint64 start)
{
    if (row < 0 || row >= m_list.count())
        return;
    rememberPosition();
    const QStringList files = m_list.files();
    m_list.select(files.at(row));
    m_current = m_list.current();
    const qint64 kept = m_positions.position(m_current);
    const qint64 from = start >= 0 ? start : kept;
    m_resumedAt = start < 0 ? kept : 0;
    m_audio = PaneroMediaPlaylist::isAudio(m_current);
    m_previews.clear();
    m_previewWanted = -1;
    m_message->hide();
    trace(QStringLiteral("play %1 from %2").arg(fileName(m_current)).arg(from));
    m_player->load(m_current, from, true);
    arrangeNext();
    fileChanged(m_current);
}

void PaneroPlayerWindow::fileChanged(const QString &path)
{
    if (path.isEmpty())
        return;
    if (path != m_current && QFileInfo(path).absoluteFilePath() != m_current) {
        // libmpv moved on to the next file by itself (no gap between tracks)
        m_positions.forget(m_current);
        if (!m_list.select(path))
            return;
        m_current = m_list.current();
        m_resumedAt = 0;
        m_audio = PaneroMediaPlaylist::isAudio(m_current);
        m_previews.clear();
        m_previewWanted = -1;
        trace(QStringLiteral("moved on to %1").arg(fileName(m_current)));
        arrangeNext();
    }
    setWindowTitle(fileName(m_current));
    m_strip->setCurrentRow(m_list.index());
    m_strip->setVisible(!m_fullScreen->isChecked() && !m_audio && m_list.count() > 1);
    m_audioPage->setVisible(m_audio);
    if (m_audio) {
        m_trackList->setCurrentRow(m_list.index());
        m_trackList->scrollToItem(m_trackList->currentItem());
        if (m_pageFor != m_current) {
            m_pageFor = m_current;
            readTags(m_tagGeneration, m_list.index(), false);
        }
        // the track list's titles and lengths: read once, when audio is first played
        if (!m_tagsStarted) {
            m_tagsStarted = true;
            readTags(m_tagGeneration, 0, true);
        }
    }
    m_subtitles->setVisible(!m_audio);
    m_saveFrameAction->setEnabled(!m_audio);
    updateTrimAction();
    m_previous->setEnabled(m_list.hasPrevious());
    m_next->setEnabled(m_list.hasNext());
    m_status->nameLabel()->setText(fileName(m_current));
    updateFacts();
    placeOverlays();
    updateAwake();
    updateAutoHide();
    if (m_resumedAt > 0 && path == m_current) {
        const qint64 at = m_resumedAt;
        m_resumedAt = 0;
        trace(QStringLiteral("resumed at %1").arg(at));
        // TOOLS-SPEC §3.1: "Resumed at 12:40 · Start Over"
        m_notice->showMessage(i18n("Resumed at %1", PaneroMediaBar::timeText(at)), i18n("Start Over"), [this]() {
            m_positions.forget(m_current);
            m_player->seek(0, true);
            m_player->setPaused(false);
        });
    }
}

void PaneroPlayerWindow::arrangeNext()
{
    // the end of a file (setting): stop, the next file (read ahead, no gap), or repeat
    m_player->setRepeat(m_atEnd == AtEnd::Repeat);
    QString next;
    if (m_atEnd == AtEnd::Next && m_list.hasNext())
        next = m_list.files().at(m_list.index() + 1);
    m_player->setNext(next);
}

void PaneroPlayerWindow::ended()
{
    m_positions.forget(m_current);
    trace(QStringLiteral("at the end of %1").arg(fileName(m_current)));
    updateAutoHide();
}

void PaneroPlayerWindow::failed(const QString &path, const QString &reason)
{
    // the next file of the list, which libmpv went on to by itself?
    const bool movedOn = !path.isEmpty() && path != m_current && m_list.select(path);
    if (movedOn) {
        m_positions.forget(m_current); // that one was played to its end
        m_current = m_list.current();
    }
    trace(QStringLiteral("cannot play %1: %2").arg(fileName(m_current), reason));
    if ((movedOn || m_skipping) && m_atEnd == AtEnd::Next && m_list.hasNext()) {
        // the list goes on without it (review 7-11)
        const QString name = fileName(m_current);
        m_skipping = true;
        play(m_list.index() + 1, -1);
        m_notice->showMessage(i18n("“%1” cannot be played and was skipped.", name));
        return;
    }
    if (movedOn)
        fileChanged(m_current); // its name in the title and the list
    m_skipping = false;
    m_message->setText(i18n("“%1” cannot be played.\n%2", fileName(m_current), reason));
    m_message->show();
    m_audioPage->hide();
    placeOverlays();
    updateAutoHide();
}

void PaneroPlayerWindow::step(int files)
{
    m_skipping = false;
    const int row = m_list.index() + files;
    if (row >= 0 && row < m_list.count())
        play(row, -1);
}

void PaneroPlayerWindow::togglePause()
{
    if (m_current.isEmpty())
        return;
    if (trimming()) {
        m_trim->togglePlay();
        return;
    }
    // after the end, Play starts the file again (PaneroMpv::setPaused)
    m_player->setPaused(!m_player->state().paused);
}

void PaneroPlayerWindow::changeVolume(int step)
{
    const int volume = qBound(0, m_player->volume() + step, 130);
    m_player->setVolume(volume);
    if (volume > 0 && m_player->state().muted)
        m_player->setMuted(false);
    KConfigGroup settings = playerSettings();
    settings.writeEntry("Volume", volume);
    m_notice->showMessage(i18n("Volume %1%", volume));
}

void PaneroPlayerWindow::rememberPosition()
{
    if (m_current.isEmpty())
        return;
    const PaneroMediaView::State state = m_player->state();
    if (!state.loaded)
        return;
    m_positions.remember(m_current, state.position, state.duration);
}

void PaneroPlayerWindow::setAtEnd(AtEnd atEnd)
{
    m_atEnd = atEnd;
    KConfigGroup settings = playerSettings();
    settings.writeEntry("At End", atEnd == AtEnd::Stop ? "stop" : atEnd == AtEnd::Repeat ? "repeat" : "next");
    arrangeNext();
}

// ---- the state ----------------------------------------------------------------------

void PaneroPlayerWindow::updateState()
{
    const PaneroMediaView::State state = m_player->state();
    m_bar->setState(state.position, state.duration, state.paused, state.muted);
    m_bar->setVolume(m_player->volume());
    updateTrimAction();
    updateAwake();
    if (m_trimWhenLoaded && (m_audio || !state.error.isEmpty())) {
        m_trimWhenLoaded = false;
    } else if (m_trimWhenLoaded && canTrim()) {
        m_trimWhenLoaded = false;
        beginTrim();
    }
    if (trimming())
        return; // the timeline shows the place; the controls stay hidden
    updateAutoHide();
}

void PaneroPlayerWindow::updateAwake()
{
    // not for music: the screen may go dark then
    const PaneroMediaView::State state = m_player->state();
    if (!m_audio && state.video && !state.paused && !state.ended && state.error.isEmpty() && !m_current.isEmpty())
        m_awake->hold(i18n("A video is playing"));
    else
        m_awake->release();
}

void PaneroPlayerWindow::updateAutoHide()
{
    // the controls hide while a video plays; they stay for audio, a pause and the end
    const PaneroMediaView::State state = m_player->state();
    const bool hide = !m_audio && state.video && !state.paused && !state.ended && state.error.isEmpty();
    if (hide == m_autoHide->isActive())
        return;
    if (hide) {
        m_autoHide->setActive(true);
        m_autoHide->showControls(true);
    } else {
        m_autoHide->setActive(false);
        m_controls->show();
        placeOverlays();
    }
}

void PaneroPlayerWindow::updateFacts()
{
    QStringList facts;
    const PaneroMediaView::State state = m_player->state();
    if (!m_audio) {
        for (const PaneroMpv::Track &track : m_player->tracks()) {
            if (track.type == QLatin1String("video") && track.selected && !track.picture && track.width > 0) {
                // as shown: a video turned by the file (a phone held upright) is taller than wide
                const bool sideways = m_player->pictureTurn() == 90 || m_player->pictureTurn() == 270;
                facts << i18nc("@info video size", "%1 × %2", sideways ? track.height : track.width, sideways ? track.width : track.height);
                break;
            }
        }
    }
    if (state.duration > 0)
        facts << PaneroMediaBar::timeText(state.duration);
    if (m_list.count() > 1)
        facts << i18nc("@info position in the folder", "%1 of %2", m_list.index() + 1, m_list.count());
    const QString text = facts.join(QStringLiteral(" · "));
    if (text != m_status->factsLabel()->text())
        trace(QStringLiteral("facts %1").arg(text));
    m_status->factsLabel()->setText(text);
}

void PaneroPlayerWindow::updateTracks()
{
    updateFacts();
    const QList<PaneroMpv::Track> tracks = m_player->tracks();
    if (tracing()) {
        QStringList list;
        for (const PaneroMpv::Track &track : tracks)
            list << QStringLiteral("%1:%2%3%4").arg(track.type).arg(track.id).arg(track.external ? QStringLiteral(":file") : QString(),
                                                                                  track.selected ? QStringLiteral(":on") : QString());
        trace(QStringLiteral("tracks %1").arg(list.join(QLatin1Char(' '))));
    }

    // subtitles: off, the files next to the video and the video's own tracks, the text size
    m_subtitlesMenu->clear();
    auto *subtitleGroup = new QActionGroup(m_subtitlesMenu);
    QAction *off = m_subtitlesMenu->addAction(i18n("Off"));
    off->setCheckable(true);
    off->setChecked(true);
    subtitleGroup->addAction(off);
    connect(off, &QAction::triggered, this, [this]() {
        m_player->setTrack(QStringLiteral("sub"), 0);
    });
    int subtitleCount = 0;
    int audioCount = 0;
    for (const PaneroMpv::Track &track : tracks) {
        if (track.type == QLatin1String("audio"))
            ++audioCount;
        if (track.type != QLatin1String("sub"))
            continue;
        ++subtitleCount;
        QStringList parts;
        if (!track.title.isEmpty())
            parts << track.title;
        if (!track.language.isEmpty())
            parts << track.language;
        QString text = parts.isEmpty() ? i18n("Track %1", track.id) : parts.join(QStringLiteral(" · "));
        if (track.external)
            text = i18nc("@action subtitles from a file next to the video", "%1 (file)", text);
        QAction *choice = m_subtitlesMenu->addAction(text);
        choice->setCheckable(true);
        choice->setChecked(track.selected);
        subtitleGroup->addAction(choice);
        const int id = track.id;
        connect(choice, &QAction::triggered, this, [this, id]() {
            m_player->setTrack(QStringLiteral("sub"), id);
        });
    }
    if (subtitleCount == 0) {
        off->setText(i18n("No Subtitles"));
        off->setEnabled(false);
    }
    m_subtitlesMenu->addSeparator();
    QMenu *size = m_subtitlesMenu->addMenu(i18n("Text Size"));
    auto *sizeGroup = new QActionGroup(size);
    const QList<QPair<QString, double>> sizes{{i18n("Small"), 0.8}, {i18n("Normal"), 1.0}, {i18n("Large"), 1.3}, {i18n("Larger"), 1.6}};
    for (const auto &choice : sizes) {
        QAction *action = size->addAction(choice.first);
        action->setCheckable(true);
        action->setChecked(qFuzzyCompare(choice.second, m_subtitleScale));
        sizeGroup->addAction(action);
        const double scale = choice.second;
        connect(action, &QAction::triggered, this, [this, scale]() {
            m_subtitleScale = scale;
            m_player->setSubtitleScale(scale);
            KConfigGroup settings = playerSettings();
            settings.writeEntry("Subtitle Size", scale);
        });
    }

    // ⋯: audio tracks, speed, chapters, frame steps, the end of a file
    m_moreMenu->clear();
    if (audioCount > 1) {
        QMenu *audio = m_moreMenu->addMenu(i18n("Audio Track"));
        auto *group = new QActionGroup(audio);
        for (const PaneroMpv::Track &track : tracks) {
            if (track.type != QLatin1String("audio"))
                continue;
            QStringList parts;
            if (!track.title.isEmpty())
                parts << track.title;
            if (!track.language.isEmpty())
                parts << track.language;
            if (track.channels > 0)
                parts << i18np("1 channel", "%1 channels", track.channels);
            QAction *choice = audio->addAction(parts.isEmpty() ? i18n("Track %1", track.id) : parts.join(QStringLiteral(" · ")));
            choice->setCheckable(true);
            choice->setChecked(track.selected);
            group->addAction(choice);
            const int id = track.id;
            connect(choice, &QAction::triggered, this, [this, id]() {
                m_player->setTrack(QStringLiteral("audio"), id);
            });
        }
    }
    QMenu *speed = m_moreMenu->addMenu(i18n("Speed"));
    auto *speedGroup = new QActionGroup(speed);
    for (double value : {0.5, 0.75, 1.0, 1.25, 1.5, 2.0}) {
        QAction *choice = speed->addAction(qFuzzyCompare(value, 1.0) ? i18n("Normal") : i18nc("@action playback speed", "%1×", QLocale().toString(value)));
        choice->setCheckable(true);
        choice->setChecked(qFuzzyCompare(value, m_player->speed()));
        speedGroup->addAction(choice);
        connect(choice, &QAction::triggered, this, [this, value]() {
            m_player->setSpeed(value);
        });
    }
    const QList<PaneroMpv::Chapter> chapters = m_player->chapters();
    if (!chapters.isEmpty()) {
        QMenu *list = m_moreMenu->addMenu(i18n("Chapters"));
        for (int i = 0; i < chapters.size(); ++i) {
            const PaneroMpv::Chapter chapter = chapters.at(i);
            const QString title = chapter.title.isEmpty() ? i18n("Chapter %1", i + 1) : chapter.title;
            QAction *choice = list->addAction(i18nc("@action chapter title and its start", "%1\t%2", title, PaneroMediaBar::timeText(chapter.start)));
            const qint64 start = chapter.start;
            connect(choice, &QAction::triggered, this, [this, start]() {
                m_player->seek(start, true);
            });
        }
    }
    m_moreMenu->addSeparator();
    // the window's own actions (their keys work without the menu; one action per key)
    m_frameBack->setEnabled(!m_audio);
    m_frameForward->setEnabled(!m_audio);
    m_moreMenu->addAction(m_frameBack);
    m_moreMenu->addAction(m_frameForward);
    m_moreMenu->addSeparator();
    QMenu *atEnd = m_moreMenu->addMenu(i18n("When a File Ends"));
    auto *endGroup = new QActionGroup(atEnd);
    const QList<QPair<QString, AtEnd>> ends{{i18n("Stop"), AtEnd::Stop}, {i18n("Play the Next File"), AtEnd::Next}, {i18n("Repeat It"), AtEnd::Repeat}};
    for (const auto &choice : ends) {
        QAction *action = atEnd->addAction(choice.first);
        action->setCheckable(true);
        action->setChecked(choice.second == m_atEnd);
        endGroup->addAction(action);
        const AtEnd value = choice.second;
        connect(action, &QAction::triggered, this, [this, value]() {
            setAtEnd(value);
        });
    }
}

// ---- layout and the mouse ---------------------------------------------------------------

void PaneroPlayerWindow::placeOverlays()
{
    const QRect area = m_stage->rect();
    m_surface->setGeometry(area);
    m_audioPage->setGeometry(area);
    m_message->setGeometry(area);
    const int width = qMin(820, area.width() - 32);
    m_controls->setFixedWidth(qMax(200, width));
    m_controls->adjustSize();
    m_controls->move((area.width() - m_controls->width()) / 2, area.height() - m_controls->height() - 18);
    m_notice->setBottomMargin(m_controls->height() + 18);
    if (m_audioPage->isVisible())
        m_audioPage->raise();
    if (m_message->isVisible())
        m_message->raise();
    m_controls->raise();
    m_notice->raise();
    updateSubtitlePlace();
    if (tracing() && m_controls->isVisible()) {
        const QRect seek(m_bar->seekBar()->mapToGlobal(QPoint()), m_bar->seekBar()->size());
        trace(QStringLiteral("seek bar %1,%2 %3x%4").arg(seek.x()).arg(seek.y()).arg(seek.width()).arg(seek.height()));
    }
}

void PaneroPlayerWindow::updateSubtitlePlace()
{
    // subtitles move up while the controls float over the bottom of the video
    int percent = 100;
    const int height = m_stage->height();
    if (m_controls->isVisible() && height > 0)
        percent = 100 - qRound(100.0 * (m_controls->height() + 26) / height);
    if (percent == m_subtitlePlace)
        return;
    m_subtitlePlace = percent;
    m_player->setSubtitlePosition(percent);
}

bool PaneroPlayerWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_strip && (event->type() == QEvent::Show || event->type() == QEvent::Resize)) {
        QTimer::singleShot(0, this, [this]() {
            const QRect item = m_strip->visualRect(m_strip->model()->index(2, 0));
            if (m_strip->isVisible() && item.isValid()) {
                const QPoint at = m_strip->viewport()->mapToGlobal(item.topLeft());
                trace(QStringLiteral("strip item 3 at %1,%2 size %3x%4").arg(at.x()).arg(at.y()).arg(item.width()).arg(item.height()));
            }
        });
    }
    if (watched == m_stage && event->type() == QEvent::Resize) {
        placeOverlays();
    } else if (watched == m_surface) {
        switch (event->type()) {
        case QEvent::MouseButtonRelease:
            // a click pauses, unless a second one comes (full screen)
            if (static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton && !m_current.isEmpty())
                m_clickTimer.start();
            break;
        case QEvent::MouseButtonDblClick:
            if (static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
                m_clickTimer.stop();
                if (!trimming()) // Trim has no full screen
                    m_fullScreen->toggle();
                return true;
            }
            break;
        case QEvent::Wheel: {
            const int delta = static_cast<QWheelEvent *>(event)->angleDelta().y();
            if (delta != 0)
                changeVolume(delta > 0 ? 5 : -5);
            return true;
        }
        default:
            break;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void PaneroPlayerWindow::setFullScreen(bool on)
{
    trace(QStringLiteral("full screen %1").arg(on ? QStringLiteral("on") : QStringLiteral("off")));
    m_header->setVisible(!on);
    m_status->setVisible(!on);
    m_strip->setVisible(!on && !m_audio && m_list.count() > 1);
    if (on) {
        m_wasMaximized = isMaximized();
        showFullScreen();
    } else if (m_wasMaximized) {
        showMaximized();
    } else {
        showNormal();
    }
    m_surface->setFocus();
}

void PaneroPlayerWindow::changeEvent(QEvent *event)
{
    // the window manager can end full screen itself
    if (event->type() == QEvent::WindowStateChange && !(windowState() & Qt::WindowFullScreen) && m_fullScreen && m_fullScreen->isChecked())
        m_fullScreen->setChecked(false);
    QMainWindow::changeEvent(event);
}

void PaneroPlayerWindow::closeEvent(QCloseEvent *event)
{
    if (trimming() && m_trim->isPlacing()) { // the old file may be in the Trash already: a moment more
        event->ignore();
        m_closeWhenSaved = true;
        PaneroClosing::setLater(this, true);
        return;
    }
    if (trimming() && m_trim->isSaving()) {
        PaneroPopup popup(this, PaneroPopup::Warning, i18n("A clip is being saved"), i18n("Closing the window stops it; nothing is kept."));
        popup.addButton(i18n("Keep Saving"), QIcon(), 2, PaneroPopup::Cancel);
        popup.addButton(i18n("Stop and Close"), QIcon(), 1, PaneroPopup::Primary);
        if (popup.run() != 1) {
            event->ignore();
            return;
        }
    }
    rememberPosition();
    m_player->stop();
    m_awake->release();
    QMainWindow::closeEvent(event);
}

// ---- previews ---------------------------------------------------------------------------

void PaneroPlayerWindow::showPreview(qint64 ms, const QPoint &anchor)
{
    const PaneroMediaView::State state = m_player->state();
    if (m_audio || !state.video || state.duration <= 0) {
        m_preview->hide();
        return;
    }
    // a frame every few seconds: 2 s for short videos, up to 30 s for films
    m_previewStep = qBound<qint64>(2000, state.duration / 120, 30000);
    const qint64 bucket = ms / m_previewStep * m_previewStep;
    m_previewTime->setText(PaneroMediaBar::timeText(ms, state.duration));
    const auto found = m_previews.constFind(bucket);
    if (found != m_previews.constEnd()) {
        m_previewImage->setPixmap(QPixmap::fromImage(*found));
        if (m_previewShown != bucket)
            trace(QStringLiteral("preview %1 ms").arg(bucket));
        m_previewShown = bucket;
    } else {
        requestPreview(bucket);
    }
    m_preview->adjustSize();
    const QRect screen = m_preview->screen() ? m_preview->screen()->availableGeometry() : QRect();
    QPoint place(anchor.x() - m_preview->width() / 2, anchor.y() - m_preview->height() - 10);
    if (screen.isValid())
        place.setX(qBound(screen.left(), place.x(), screen.right() - m_preview->width()));
    m_preview->move(place);
    m_preview->show();
}

void PaneroPlayerWindow::requestPreview(qint64 bucket)
{
    // one at a time; the newest wish wins
    m_previewWanted = bucket;
    if (m_previewBusy)
        return;
    m_previewBusy = true;
    m_previewWanted = -1;
    const QString path = m_current;
    auto *watcher = new QFutureWatcher<QImage>(this);
    connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, bucket, path]() {
        QImage image = watcher->result();
        watcher->deleteLater();
        m_previewBusy = false;
        if (path != m_current)
            return;
        if (image.isNull()) {
            image = QImage(160, 90, QImage::Format_RGB32);
            image.fill(Qt::black);
        }
        if (m_previews.size() > 400)
            m_previews.clear();
        m_previews.insert(bucket, image);
        if (m_preview->isVisible() && (m_previewWanted < 0 || m_previewWanted == bucket)) {
            m_previewImage->setPixmap(QPixmap::fromImage(image));
            m_previewShown = bucket;
            trace(QStringLiteral("preview %1 ms").arg(bucket));
        }
        if (m_previewWanted >= 0 && m_previewWanted != bucket && m_preview->isVisible()) {
            const qint64 wanted = m_previewWanted;
            if (m_previews.contains(wanted)) {
                m_previewImage->setPixmap(QPixmap::fromImage(m_previews.value(wanted)));
                m_previewWanted = -1;
            } else {
                requestPreview(wanted);
            }
        }
    });
    watcher->setFuture(QtConcurrent::run(mediaPool(), [path, bucket]() {
        return PaneroMediaProbe::frameAt(path, bucket, 160);
    }));
}

// ---- audio ------------------------------------------------------------------------------

void PaneroPlayerWindow::fillAudioPage()
{
    ++m_tagGeneration;
    m_trackList->clear();
    const QIcon note = PaneroToolIcons::icon(QStringLiteral("panero-audio"));
    const QStringList files = m_list.files();
    for (int i = 0; i < files.size(); ++i) {
        auto *item = new QListWidgetItem(note, QStringLiteral("%1.  %2").arg(i + 1).arg(QFileInfo(files.at(i)).completeBaseName()), m_trackList);
        item->setToolTip(fileName(files.at(i)));
    }
    // the titles and lengths are read when an audio file plays (fileChanged)
    m_tagsStarted = false;
    m_pageFor.clear();
}

void PaneroPlayerWindow::readTags(int generation, int row, bool chain)
{
    const QStringList files = m_list.files();
    if (generation != m_tagGeneration || row < 0 || row >= files.size())
        return;
    const QString path = files.at(row);
    // on a cloud drive only the file that plays is read, not the whole folder (7-5)
    if (chain && PaneroSlowPaths::isSlowPath(path))
        return;
    auto *watcher = new QFutureWatcher<PaneroMediaProvider::Probe>(this);
    connect(watcher, &QFutureWatcher<PaneroMediaProvider::Probe>::finished, this, [this, watcher, generation, row, path, chain]() {
        const PaneroMediaProvider::Probe probe = watcher->result();
        watcher->deleteLater();
        if (generation != m_tagGeneration)
            return;
        if (QListWidgetItem *item = m_trackList->item(row)) {
            const QString title = probe.title.isEmpty() ? QFileInfo(path).completeBaseName() : probe.title;
            QString text = QStringLiteral("%1.  %2").arg(row + 1).arg(title);
            if (!probe.artist.isEmpty())
                text += QStringLiteral(" — ") + probe.artist;
            if (probe.duration > 0)
                text += QStringLiteral("   ") + PaneroMediaBar::timeText(probe.duration);
            item->setText(text);
            if (!probe.frame.isNull())
                item->setIcon(QIcon(QPixmap::fromImage(probe.frame.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation))));
        }
        if (path == m_current && !chain) {
            const QImage cover = probe.frame;
            if (cover.isNull()) {
                m_cover->setPixmap(PaneroToolIcons::icon(QStringLiteral("panero-audio")).pixmap(QSize(120, 120)));
            } else {
                const qreal ratio = devicePixelRatioF();
                QPixmap pixmap = QPixmap::fromImage(cover.scaled(QSize(300, 300) * ratio, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                pixmap.setDevicePixelRatio(ratio);
                m_cover->setPixmap(pixmap);
            }
            m_trackTitle->setText(probe.title.isEmpty() ? QFileInfo(path).completeBaseName() : probe.title);
            QStringList details;
            if (!probe.artist.isEmpty())
                details << probe.artist;
            if (!probe.album.isEmpty())
                details << probe.album;
            m_trackDetails->setText(details.join(QStringLiteral(" · ")));
            trace(QStringLiteral("audio page %1 cover=%2").arg(fileName(path)).arg(!cover.isNull()));
        }
        // the list fills in order; the current file is also asked for out of turn
        if (chain)
            readTags(generation, row + 1, true);
    });
    // the playing file's cover large; the list's small
    const int side = !chain && path == m_current ? 600 : 96;
    watcher->setFuture(QtConcurrent::run(mediaPool(), [path, side]() {
        return PaneroMediaProbe::probe(path, side);
    }));
}

// ---- Trim (MED-3) ------------------------------------------------------------------------

bool PaneroPlayerWindow::trimming() const
{
    return m_trim && m_trim->isActive();
}

bool PaneroPlayerWindow::canTrim() const
{
    const PaneroMediaView::State state = m_player->state();
    return !m_current.isEmpty() && !m_audio && state.loaded && state.video && state.duration > PaneroTrimTimeline::shortest() * 2
        && state.error.isEmpty();
}

void PaneroPlayerWindow::updateTrimAction()
{
    const bool available = canTrim() && !trimming();
    if (m_trimAction->isEnabled() == available)
        return;
    m_trimAction->setEnabled(available);
    trace(QStringLiteral("trim available %1").arg(available ? 1 : 0));
}

void PaneroPlayerWindow::beginTrim()
{
    if (trimming() || !canTrim())
        return;
    if (m_fullScreen->isChecked())
        m_fullScreen->setChecked(false);
    if (!m_trim) {
        m_trim = new PaneroTrimMode(this, m_player, s_host);
        m_column->insertWidget(1, m_trim->timeline());
        connect(m_trim, &PaneroTrimMode::leaveRequested, this, &PaneroPlayerWindow::endTrim);
        connect(m_trim, &PaneroTrimMode::savingEnded, this, [this]() {
            if (m_closeWhenSaved) {
                m_closeWhenSaved = false;
                PaneroClosing::setLater(this, false);
                close();
            }
        });
        connect(m_trim, &PaneroTrimMode::saved, this, [this](const QString &path, const QString &message) {
            endTrim();
            // the clip in the list of this folder; the original replaced: the clip plays
            const bool replaced = QFileInfo(path).absoluteFilePath() == QFileInfo(m_current).absoluteFilePath();
            if (replaced) {
                openFiles({path}, 0);
                m_notice->showMessage(message);
                return;
            }
            m_notice->showMessage(message, i18n("Play It"), [this, path]() {
                openFiles({path}, 0);
            });
        });
    }
    // the next file must not start by itself while the selection plays to the end
    m_player->setNext(QString());
    m_player->setRepeat(false);
    m_header->hide();
    m_strip->hide();
    m_preview->hide();
    m_autoHide->setActive(false);
    m_controls->hide();
    for (QAction *action : {m_open, m_previous, m_next, m_fullScreen, m_info, m_saveFrameAction, m_trimAction})
        action->setEnabled(false);
    m_status->nameLabel()->setText(i18nc("@info status line in Trim", "%1 · Trim", fileName(m_current)));
    m_trim->begin(m_current, m_player->state().duration);
    m_surface->setFocus();
}

void PaneroPlayerWindow::endTrim()
{
    if (!trimming())
        return;
    m_trim->end();
    m_header->show();
    m_strip->setVisible(!m_audio && m_list.count() > 1);
    m_open->setEnabled(true);
    m_previous->setEnabled(m_list.hasPrevious());
    m_next->setEnabled(m_list.hasNext());
    m_fullScreen->setEnabled(true);
    m_info->setEnabled(true);
    m_saveFrameAction->setEnabled(!m_audio);
    updateTrimAction();
    m_status->nameLabel()->setText(fileName(m_current));
    arrangeNext();
    m_controls->show();
    placeOverlays();
    updateAutoHide();
    m_surface->setFocus();
}

// ---- commands ---------------------------------------------------------------------------

void PaneroPlayerWindow::chooseFile()
{
    if (PaneroFileChooser::isOpen(this))
        return;
    PaneroFileChooser::Request request;
    request.title = i18n("Open a Video or Audio File");
    request.action = i18n("Open");
    request.nameFilters = mediaFilters();
    request.multiple = true;
    request.startFolder = m_current.isEmpty() ? QString() : QFileInfo(m_current).absolutePath();
    request.settingsGroup = QStringLiteral("Player");
    QPointer<PaneroPlayerWindow> self(this);
    PaneroFileChooser::choose(this, request, [self](const QStringList &paths) {
        if (!self)
            return;
        if (!paths.isEmpty())
            self->openFiles(paths, -1);
        self->m_surface->setFocus();
    });
}

void PaneroPlayerWindow::fillOpenIn()
{
    m_openInMenu->clear();
    if (m_current.isEmpty()) {
        m_openInMenu->addAction(i18n("No File Is Open"))->setEnabled(false);
        return;
    }
#ifdef Q_OS_WIN
    connect(m_openInMenu->addAction(i18n("Choose a Program…")), &QAction::triggered, this, [this]() {
        m_player->setPaused(true);
        PaneroWinOpen::openWith({QUrl::fromLocalFile(m_current)}, this);
    });
#else
    const QString mime = QMimeDatabase().mimeTypeForFile(m_current, QMimeDatabase::MatchExtension).name();
    const KService::List services = KApplicationTrader::queryByMimeType(mime, [](const KService::Ptr &service) {
        return !service->desktopEntryName().startsWith(QLatin1String("io.github.norbcraft.panero"));
    });
    for (const KService::Ptr &service : services) {
        QAction *action = m_openInMenu->addAction(QIcon::fromTheme(service->icon()), service->name());
        const KService::Ptr chosen = service;
        connect(action, &QAction::triggered, this, [this, chosen]() {
            m_player->setPaused(true);
            auto *job = new KIO::ApplicationLauncherJob(chosen);
            job->setUrls({QUrl::fromLocalFile(m_current)});
            job->setUiDelegate(nullptr);
            connect(job, &KJob::result, this, [this, job, chosen]() {
                if (!job->error() || job->error() == KJob::KilledJobError)
                    return;
                if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                    qInfo("ui: player open-in failed: %s", qPrintable(job->errorString()));
                PaneroPopup popup(this, PaneroPopup::Error, i18n("“%1” could not be started", chosen->name()), job->errorString());
                popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
                popup.run();
            });
            job->start();
        });
    }
    if (services.isEmpty())
        m_openInMenu->addAction(i18n("No Other Program Opens This File"))->setEnabled(false);
#endif
}

void PaneroPlayerWindow::showInfo()
{
    if (m_current.isEmpty())
        return;
    const QFileInfo file(m_current);
    PaneroPopup popup(this, PaneroPopup::Information, m_player->title().isEmpty() ? file.fileName() : m_player->title());
    QStringList lines;
    lines << i18n("File: %1", file.fileName());
    const PaneroMediaView::State state = m_player->state();
    if (state.duration > 0)
        lines << i18n("Length: %1", PaneroMediaBar::timeText(state.duration));
    int subtitles = 0;
    for (const PaneroMpv::Track &track : m_player->tracks()) {
        if (track.type == QLatin1String("video") && !track.picture && track.selected) {
            const bool sideways = m_player->pictureTurn() == 90 || m_player->pictureTurn() == 270;
            QString line = i18n("Video: %1, %2 × %3", track.codec, sideways ? track.height : track.width, sideways ? track.width : track.height);
            if (track.fps > 0)
                line += i18nc("@info frames per second", ", %1 fps", QLocale().toString(track.fps, 'f', qFuzzyCompare(track.fps, double(qRound(track.fps))) ? 0 : 2));
            lines << line;
        } else if (track.type == QLatin1String("audio") && track.selected) {
            QString line = i18n("Sound: %1", track.codec);
            if (track.channels > 0)
                line += QStringLiteral(", ") + i18np("1 channel", "%1 channels", track.channels);
            if (track.sampleRate > 0)
                line += QStringLiteral(", ") + i18n("%1 kHz", QLocale().toString(track.sampleRate / 1000.0, 'f', 1));
            lines << line;
        } else if (track.type == QLatin1String("sub")) {
            ++subtitles;
        }
    }
    if (subtitles > 0)
        lines << i18np("1 subtitle track", "%1 subtitle tracks", subtitles);
    lines << i18n("Size: %1", KFormat().formatByteSize(double(file.size())));
    popup.setFacts(lines);
    popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
    popup.run();
}

void PaneroPlayerWindow::saveFrame(const QString &suffix)
{
    if (m_audio || m_current.isEmpty())
        return;
    // the frame on screen now, at the video's own size (TOOLS-SPEC §3.1)
    const QImage frame = m_player->currentFrame();
    const qint64 at = m_player->state().position;
    if (frame.isNull()) {
        m_notice->showMessage(i18n("There is no frame to save yet."));
        return;
    }
    trace(QStringLiteral("save frame %1x%2 at %3").arg(frame.width()).arg(frame.height()).arg(at));
    const QFileInfo video(m_current);
    PaneroSavePopup::Request request;
    request.title = i18n("Save Frame");
    request.name = QStringLiteral("%1 %2").arg(video.completeBaseName(), PaneroMediaBar::timeText(at).replace(QLatin1Char(':'), QLatin1Char('.')));
    request.suffix = suffix;
    request.what = i18n("the frame at %1, %2 × %3 pixels", PaneroMediaBar::timeText(at), frame.width(), frame.height());
    request.fileFolder = PaneroAccess::mayAdd(video.absolutePath()) ? video.absolutePath() : QString();
    request.settingsGroup = QStringLiteral("Player");
    QPointer<PaneroPlayerWindow> self(this);
    PaneroSavePopup::ask(this, request, [self, frame, suffix](const PaneroSavePopup::Result &result) {
        if (!self || result.files.isEmpty())
            return;
        self->writeFrame(frame, result, suffix);
    });
}

void PaneroPlayerWindow::writeFrame(const QImage &frame, const PaneroSavePopup::Result &chosen, const QString &suffix)
{
    const QString target = chosen.files.first();
    const bool keepExisting = chosen.keepExisting;
    const QStringList replaced = chosen.replaced;
    // written next to the target, read back, then put in place; a file of the same name goes to the Trash
    const QString folder = QFileInfo(target).absolutePath();
    auto *watcher = new QFutureWatcher<FrameWrite>(this);
    QPointer<PaneroPlayerWindow> self(this);
    connect(watcher, &QFutureWatcher<FrameWrite>::finished, this, [self, watcher, target, keepExisting, replaced]() {
        const FrameWrite written = watcher->result();
        watcher->deleteLater();
        if (!self)
            return;
        auto fail = [self](const QString &detail) {
            self->trace(QStringLiteral("frame not saved: %1").arg(detail));
            PaneroPopup popup(self, PaneroPopup::Error, i18n("The frame was not saved"), detail);
            popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
            popup.run();
        };
        if (!written.error.isEmpty()) {
            fail(written.error);
            return;
        }
        PaneroNewFiles::place({{written.staged, target}}, keepExisting, replaced, self, [self, fail](const PaneroNewFiles::Placed &placed) {
            if (!placed.error.isEmpty()) {
                fail(placed.error);
                return;
            }
            const QString path = placed.paths().first();
            const QString name = QFileInfo(path).fileName();
            self->trace(QStringLiteral("frame saved %1").arg(path));
            if (s_host)
                s_host->recordUndo(i18n("Und&o: Create %1", name), PaneroSavePopup::undoOf(placed));
            self->m_notice->showMessage(i18n("Saved “%1”.", name));
        });
    });
    watcher->setFuture(QtConcurrent::run([frame, folder, suffix]() {
        FrameWrite result;
        QTemporaryFile staged(folder + QStringLiteral("/.panero-frame-XXXXXX.") + suffix);
        staged.setAutoRemove(false);
        if (!staged.open()) {
            result.error = i18n("Panero cannot write in %1.", folder);
            return result;
        }
        QImageWriter writer(&staged, suffix == QLatin1String("png") ? "png" : "jpeg");
        if (suffix != QLatin1String("png"))
            writer.setQuality(92);
        const bool ok = writer.write(frame);
        staged.close();
        // read back: a full disk or a broken encoder must not leave a damaged photo
        if (!ok || QImageReader(staged.fileName()).size() != frame.size()) {
            QFile::remove(staged.fileName());
            result.error = ok ? i18n("The written file could not be read back.") : writer.errorString();
            return result;
        }
        result.staged = staged.fileName();
        return result;
    }));
}

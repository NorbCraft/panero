/*
    SPDX-FileCopyrightText: 2000 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2000 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "krusader.h"
#include "Dialogs/paneromessage.h"
#include "panerosessionend.h"
#include "panerowording.h"
#include "paneronavigation.h"
#include "paneroviewmodeaction.h"
#include "panerotoolbar.h"
#include "Panel/paneroappearance.h"

#include <QFile>
#include <QActionGroup>
#include <QMenu>
#include <QProcess>
#include <QToolButton>
#include <KConfigWidgets/KHamburgerMenu>
#include <KConfigWidgets/KStandardAction>
#include <KWidgetsAddons/KToggleAction>
#include "icon.h"
#include "Panel/krpanel.h"
#include "Panel/listpanel.h"
#include "Panel/panelfunc.h"

#include <QGuiApplication>
#include <QScreen>

// QtCore
#include <QDir>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QPointer>
#include <QTimer>
#include <QStringList>
#include <QStandardPaths>
// QtGui
#include <QMoveEvent>
#include <QResizeEvent>
// QtWidgets
#include <QApplication>
#include <QMenuBar>
#include <QDesktopWidget>
// QtDBus

#include <KConfigCore/KSharedConfig>
#include <KConfigGui/KWindowConfig>
#include <KI18n/KLocalizedString>
#include <KXmlGui/KActionCollection>
#include <KXmlGui/KXMLGUIFactory>
#include <KXmlGui/KToolBar>
#include <KWidgetsAddons/KAcceleratorManager>
#include <KWidgetsAddons/KCursor>
#include <KWidgetsAddons/KMessageBox>
#include <KWidgetsAddons/KToggleAction>
#include <KWidgetsAddons/KToolBarPopupAction>
#include <KWindowSystem/KStartupInfo>
#include <KWindowSystem/KWindowSystem>
#include <utility>

#include "defaults.h"
#include "kractions.h"
#include "krarchandler.h"
#include "krglobal.h"
#include "krservices.h"
#include "krslots.h"
#include "krtrashhandler.h"
#include "krusaderversion.h"
#include "krusaderview.h"
#include "panelmanager.h"
#include "tabactions.h"

#ifndef Q_OS_WIN
#include <unistd.h>
#endif

#include "BookMan/krbookmarkhandler.h"
#include "Dialogs/checksumdlg.h"
#include "Dialogs/krpleasewait.h"
#include "Dialogs/popularurls.h"
#include "FileSystem/fileitem.h"
#include "FileSystem/krpermhandler.h"
#include "GUI/kcmdline.h"
#include "GUI/kfnkeys.h"
#include "GUI/krremoteencodingmenu.h"
#include "GUI/krusaderstatus.h"
#include "GUI/panerodrivefilter.h"
#include "GUI/terminaldock.h"
#include "JobMan/jobman.h"
#include "JobMan/panerojobwindow.h"
#include "Konfigurator/kgprotocols.h"
#include "MountMan/kmountman.h"
#include "Panel/PanelView/krview.h"
#include "Panel/PanelView/krviewfactory.h"
#include "Panel/krcolorcache.h"
#include "Panel/krpanel.h"
#include "Panel/listpanelactions.h"
#include "Panel/viewactions.h"
#ifndef Q_OS_WIN
#include "Cloud/panerocloud.h"
#include "Cloud/panerouploads.h"
#endif
#include "paneroinstance.h"
#include "ToolKit/paneroclosing.h"
#include "UserAction/expander.h"
// This makes gcc-4.1 happy. Warning about possible problem with KrAction's dtor not called
#include "UserAction/kraction.h"
#include "UserAction/useraction.h"

// define the static members
Krusader *Krusader::App = nullptr;

// construct the views, statusbar and menu bars and prepare Krusader to start
// (Windows: plain Qt::Window. Explicit title/help hints make Qt draw a dialog
// frame there - only "?" and a disabled close button, no minimize/maximize;
// X11/Wayland window managers ignore these hints.)
Krusader::Krusader(const QCommandLineParser &parser) : KParts::MainWindow(nullptr,
#ifdef Q_OS_WIN
                Qt::Window),
#else
                Qt::Window | Qt::WindowTitleHint | Qt::WindowContextHelpButtonHint),
#endif
        _listPanelActions(nullptr), isStarting(true), _quit(false)
{
    // create the "krusader"
    App = this;
    krMainWindow = this;
    SLOTS = new KrSlots(this);
    setXMLFile(QStringLiteral("paneroui.rc"));   // kpart-related xml file

    plzWait = new KrPleaseWaitHandler(this);

    versionControl(); // Panero: the first run no longer changes the start size (FS-1)

    QString message;
    switch (krConfig->accessMode()) {
    case KConfigBase::NoAccess :
        message = "Panero's configuration file can't be found. Default values will be used.";
        break;
    case KConfigBase::ReadOnly :
        message = "Panero's configuration file is in READ ONLY mode. Changed values will not be saved.";
        break;
    case KConfigBase::ReadWrite :
        message = "";
        break;
    }
    if (!message.isEmpty()) {
        PaneroMessage::error(krApp, message);
    }

    // create an object that manages archives in several parts of the source code
    KrGlobal::arcMan = new KrArcHandler(this);

    // create MountMan
    KrGlobal::mountMan = new KMountMan(this);
    connect(KrGlobal::mountMan, &KMountMan::refreshPanel, SLOTS, &KrSlots::refresh);

    // create popular URLs container
    _popularUrls = new PopularUrls(this);

    // create bookman
    krBookMan = new KrBookmarkHandler(this);

    // create job manager
    krJobMan = new JobMan(this);
    // the Activity button's look (Settings › Look) applies at once
    connect(PaneroAppearance::instance(), &PaneroAppearance::settingsChanged, this, []() {
        static_cast<PaneroJobsAction *>(krJobMan->jobsAction())->reloadLook();
    });

    // create the main view
    MAIN_VIEW = new KrusaderView(this);

    // setup all the krusader's actions
    setupActions();

    // init the permission handler class
    KrPermHandler::init();

    // init the protocol handler
    KgProtocols::init();

    const KConfigGroup lookFeelGroup(krConfig, "Look&Feel");
    FileItem::loadUserDefinedFolderIcons(lookFeelGroup.readEntry("Load User Defined Folder Icons",
                                                                 _UserDefinedFolderIcons));

    const KConfigGroup startupGroup(krConfig, "Startup");
    QString startProfile = startupGroup.readEntry("Starter Profile Name", QString());

    QList<QUrl> leftTabs;
    QList<QUrl> rightTabs;

    // get command-line arguments
    if (parser.isSet("left")) {
        leftTabs = KrServices::toUrlList(parser.value("left").split(','));
        startProfile.clear();
    }
    if (parser.isSet("right")) {
        rightTabs = KrServices::toUrlList(parser.value("right").split(','));
        startProfile.clear();
    }
    if (parser.isSet("profile"))
        startProfile = parser.value("profile");

    if (!startProfile.isEmpty()) {
        leftTabs.clear();
        rightTabs.clear();
    }
    // starting the panels
    MAIN_VIEW->start(startupGroup, startProfile.isEmpty(), leftTabs, rightTabs);

    // create a status bar
    auto *status = new KrusaderStatus(this);
    setStatusBar(status);
    status->setWhatsThis(i18n("Statusbar will show basic information "
                              "about file below mouse pointer."));

    // create tray icon (if needed)
    const bool startToTray = startupGroup.readEntry("Start To Tray", _StartToTray);
    setTray(startToTray);

    setCentralWidget(MAIN_VIEW);
    // no letters given out by KDE: they made access keys of folder names in the path bars and
    // the tabs (Alt+D opened a menu), another letter in every folder
    KAcceleratorManager::setNoAccel(MAIN_VIEW);

    // Panero: single navigation sidebar (pins + folder tree) following the active panel
    _navigationDock = new PaneroNavigationDock(this);
    KAcceleratorManager::setNoAccel(_navigationDock); // (see MAIN_VIEW above)
    addDockWidget(Qt::LeftDockWidgetArea, _navigationDock);
    connect(MAIN_VIEW, &KrusaderView::activeLocationChanged, _navigationDock, &PaneroNavigationDock::activeLocationChanged);
    // window title "<folder> — Panero" (KMainWindow appends the application name)
    setCaption(QString());
    connect(MAIN_VIEW, &KrusaderView::activeLocationChanged, this, [this](const QUrl &url) {
        QString folder = url.adjusted(QUrl::StripTrailingSlash).fileName();
        if (url.scheme() == QLatin1String("trash") && folder.isEmpty())
            folder = i18n("Trash");
        if (folder.isEmpty())
            folder = url.toDisplayString(QUrl::PreferLocalFile);
        setCaption(folder);
    });
    {
        QAction *toggleNavigation = _navigationDock->toggleViewAction();
        toggleNavigation->setIcon(Icon(QStringLiteral("view-list-tree")));
        toggleNavigation->setText(i18n("&Sidebar")); // Panero: one name (W-28)
        toggleNavigation->setToolTip(i18n("Show or hide the sidebar: pinned folders, cloud drives and the folder tree"));
        actionCollection()->addAction(QStringLiteral("panero toggle navigation"), toggleNavigation);
        actionCollection()->addAction(QStringLiteral("panero sidebar button"),
                                      new PaneroSidebarButtonAction(toggleNavigation, this));
    }
    setupPaneroToolbarLabels();
    {
        // Settings > Show Menubar; with the menu bar hidden, the menu button at the end
        // of the toolbar (KHamburgerMenu) offers the same menus
        KToggleAction *showMenubar = KStandardAction::showMenubar(nullptr, nullptr, actionCollection());
        showMenubar->setText(i18n("Show &Menu Bar")); // Panero: W-40
        // Ctrl+M is Multi-Rename (D-019), not Show Menubar
        actionCollection()->setDefaultShortcuts(showMenubar, {});
        connect(showMenubar, &QAction::toggled, this, [this](bool on) { menuBar()->setVisible(on); });
        KHamburgerMenu *menuButton = KStandardAction::hamburgerMenu(nullptr, nullptr, actionCollection());
        menuButton->setMenuBar(menuBar());
        menuButton->setText(i18n("Menu"));
        menuButton->setIconText(i18n("Menu"));
        menuButton->setShowMenuBarAction(showMenubar);
        // the "three lines" icon: the desktop's symbolic open-menu icon in the toolbar's
        // text colour (Zorin draws application-menu as a gear), else Breeze's
        // with the Panero Line icons the theme itself has the line icons
        auto lineIcons = []() {
            return KConfigGroup(krConfig, "Panero Appearance").readEntry("Icon Set", QStringLiteral("line")) == QLatin1String("line");
        };
        auto menuIcon = [menuButton, lineIcons]() {
            if (lineIcons()) {
                menuButton->setIcon(QIcon::fromTheme(QStringLiteral("application-menu")));
                return;
            }
            const QIcon symbolic = PaneroAppearance::symbolicIcon(QStringLiteral("open-menu-symbolic"),
                                                                  QApplication::palette().color(QPalette::ButtonText));
            menuButton->setIcon(!symbolic.isNull() ? symbolic : Icon(QStringLiteral("application-menu")));
        };
        // the View & Colors button: the classic cogwheel, in the same way
        auto gearIcon = [this, lineIcons]() {
            QAction *settings = actionCollection()->action(QStringLiteral("panero view colors"));
            if (lineIcons()) {
                if (settings)
                    settings->setIcon(QIcon::fromTheme(QStringLiteral("configure")));
                return;
            }
            const QIcon symbolic = PaneroAppearance::symbolicIcon(QStringLiteral("emblem-system-symbolic"),
                                                                  QApplication::palette().color(QPalette::ButtonText));
            if (settings)
                settings->setIcon(!symbolic.isNull() ? symbolic : Icon(QStringLiteral("configure")));
        };
        gearIcon();
        connect(PaneroAppearance::instance(), &PaneroAppearance::appearanceChanged, this, gearIcon);
        menuIcon();
        connect(PaneroAppearance::instance(), &PaneroAppearance::appearanceChanged, menuButton, menuIcon);
    }

    // manage our keyboard short-cuts
    //KAcceleratorManager::manage(this,true);

    setCursor(Qt::ArrowCursor);

    if (! startProfile.isEmpty())
        MAIN_VIEW->profiles(startProfile);

    // restore gui settings
    {
        // now, check if we need to create a konsole_part
        // call the XML GUI function to draw the UI
        createGUI(MAIN_VIEW->terminalDock()->part());

        // this needs to be called AFTER createGUI() !!!
        updateUserActions();
        _listPanelActions->guiUpdated();

        // not using this. See savePosition()
        //applyMainWindowSettings();

        const KConfigGroup cfgToolbar(krConfig, "Main Toolbar");
        toolBar()->applySettings(cfgToolbar);
        toolBar()->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(toolBar(), &QWidget::customContextMenuRequested, this, [this](const QPoint &position) {
            KToolBar *bar = toolBar();
            QMenu menu(bar);
            const auto save = [bar]() {
                KConfigGroup settings(krConfig, "Main Toolbar");
                bar->saveSettings(settings);
                settings.sync();
            };
            QMenu *size = menu.addMenu(i18n("Icon Size"));
            // Panero (D-046): one choice of several reads as radio bullets, as in the drive menus
            auto *sizeGroup = new QActionGroup(size);
            sizeGroup->setExclusive(true);
            const QList<QPair<int, QString>> sizes{
                {16, i18nc("toolbar icon size", "Small (16 px)")},
                {22, i18nc("toolbar icon size", "Medium (22 px)")},
                {32, i18nc("toolbar icon size", "Large (32 px)")}};
            for (const auto &option : sizes) {
                const int pixels = option.first;
                QAction *action = size->addAction(option.second);
                action->setCheckable(true);
                sizeGroup->addAction(action);
                action->setChecked(bar->iconSize().width() == pixels);
                connect(action, &QAction::triggered, bar, [bar, pixels, save]() {
                    bar->setIconDimensions(pixels);
                    save();
                    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                        fprintf(stderr, "ui: toolbar icon size=%d\n", bar->iconSize().width());
                });
            }
            QMenu *text = menu.addMenu(i18n("Text Position"));
            auto *textGroup = new QActionGroup(text);
            textGroup->setExclusive(true);
            const QList<QPair<Qt::ToolButtonStyle, QString>> styles{
                {Qt::ToolButtonIconOnly, i18n("Icons Only")},
                {Qt::ToolButtonTextOnly, i18n("Text Only")},
                {Qt::ToolButtonTextBesideIcon, i18n("Text Beside Icons")},
                {Qt::ToolButtonTextUnderIcon, i18n("Text Under Icons")}};
            for (const auto &option : styles) {
                QAction *action = text->addAction(option.second);
                action->setCheckable(true);
                textGroup->addAction(action);
                action->setChecked(bar->toolButtonStyle() == option.first);
                connect(action, &QAction::triggered, bar, [bar, option, save]() {
                    bar->setToolButtonStyle(option.first);
                    save();
                });
            }
            QAction *lock = menu.addAction(i18n("Lock Toolbar Positions"));
            lock->setCheckable(true);
            lock->setChecked(KToolBar::toolBarsLocked());
            connect(lock, &QAction::toggled, bar, &KToolBar::setToolBarsLocked);
            if (auto *configure = actionCollection()->action(QStringLiteral("options_configure_toolbars")))
                menu.addAction(configure);
            menu.exec(bar->mapToGlobal(position));
        });

        const KConfigGroup cfgJobBar(krConfig, "Job Toolbar");
        toolBar("jobToolBar")->applySettings(cfgJobBar);
        // Panero: the job toolbar starts hidden (copy/move show their own progress);
        // Settings > Toolbars > Show Job Toolbar brings it back and is remembered
        if (!cfgJobBar.hasKey("Hidden"))
            toolBar("jobToolBar")->hide();

        const KConfigGroup cfgActionsBar(krConfig, "Actions Toolbar");
        toolBar("actionsToolBar")->applySettings(cfgActionsBar);
        // Panero: the actions toolbar (user actions) is an empty strip unless the user
        // put actions on it; Settings > Toolbars > Show Actions Toolbar still works
        if (toolBar("actionsToolBar")->actions().isEmpty())
            toolBar("actionsToolBar")->hide();

        // the main toolbar owns its whole row (its spacer pushes the appearance button to
        // the right edge); the optional actions/job toolbars go below it when shown
        insertToolBarBreak(toolBar("actionsToolBar"));
        insertToolBarBreak(toolBar("jobToolBar"));

        _navigationDock->restoreSettings();
        emit MAIN_VIEW->activeLocationChanged(ACTIVE_PANEL->virtualPath(), ACTIVE_PANEL->gui->isLeft()); // sidebar + title

        // restore toolbars position and visibility
        restoreState(startupGroup.readEntry("State", QByteArray()));

        const bool hoverDetails = startupGroup.readEntry("Show Hover Details", _ShowStatusBar);
        statusBar()->setVisible(hoverDetails);
        KrActions::actShowStatusBar->setChecked(hoverDetails);
        if (QAction *showMenubar = actionCollection()->action(KStandardAction::name(KStandardAction::ShowMenubar)))
            showMenubar->setChecked(startupGroup.readEntry("Show menubar", false));
        // Panero: the menu button at the end of the toolbar replaces the menu bar (D-013)
        menuBar()->setVisible(startupGroup.readEntry("Show menubar", false));

        MAIN_VIEW->updateGUI(startupGroup);

        // popular urls
        _popularUrls->load();
    }

    // (first run: the first-start assistant ran before the window was created,
    // main.cpp; no Konfigurator, D-022)

    // Panero: also on the first run (upstream skipped it, so the window opened at Qt's
    // default size, about 840x600, where the Name column collapses; FS-1, D-045)
    {
        KConfigGroup cfg(krConfig, "Private");
        move(cfg.readEntry("Start Position", _StartPosition));
        resize(cfg.readEntry("Start Size", _StartSize));
        // a second window does not cover the first one
        const QRect beside = PaneroInstance::besideOther();
        if (beside.isValid()) {
            move(beside.topLeft());
            resize(beside.size());
            m_besideSize = beside.size();
        }
    }

    // view initialized; show window or only tray
    if (parser.isSet(QStringLiteral("background"))) {
        // started by a dialog of another program that wants a cloud drive
        m_background = true;
        showMinimized();
    } else if (!startToTray) {
        show();
    }

    KrTrashHandler::startWatcher();
    isStarting = false;

    //HACK - used by [ListerTextArea|KrSearchDialog|LocateDlg]:keyPressEvent()
    KrGlobal::copyShortcut = _listPanelActions->actCopy->shortcut();

    //HACK: make sure the active view becomes focused
    // for some reason sometimes the active view cannot be focused immediately at this point,
    // so queue it for the main loop
    QTimer::singleShot(0, ACTIVE_PANEL->view->widget(), QOverload<>::of(&QWidget::setFocus));

    auto *startupInfo = new KStartupInfo(0, this);
    connect(startupInfo, &KStartupInfo::gotNewStartup,
            this, &Krusader::slotGotNewStartup);
    connect(startupInfo, &KStartupInfo::gotRemoveStartup,
            this, &Krusader::slotGotRemoveStartup);
}

Krusader::~Krusader()
{
    KrTrashHandler::stopWatcher();

    delete MAIN_VIEW;
    MAIN_VIEW = nullptr;
    App = nullptr;
}

void Krusader::setTray(bool forceCreation)
{
    const bool trayIsNeeded = forceCreation || KConfigGroup(krConfig, "Look&Feel")
                                               .readEntry("Minimize To Tray", _ShowTrayIcon);
    if (!sysTray && trayIsNeeded) {
        sysTray = new KStatusNotifierItem(this);
        sysTray->setIconByName(appIconName());
        // we have our own "quit" method, re-connect
        QAction *quitAction = sysTray->action(QStringLiteral("quit"));
        if (quitAction) {
            disconnect(quitAction, &QAction::triggered, nullptr, nullptr);
            connect(quitAction, &QAction::triggered, this, &Krusader::quit);
        }
    } else if (sysTray && !trayIsNeeded) {
        // user does not want tray anymore :(
        sysTray->deleteLater();
    }
}

bool Krusader::versionControl()
{
    // create config file
    krConfig = KSharedConfig::openConfig().data();
    KConfigGroup nogroup(krConfig, QString());
    const bool firstRun = nogroup.readEntry("First Time", true);
    KrGlobal::sCurrentConfigVersion = nogroup.readEntry("Config Version", -1);

    // first installation: Panero's first-start assistant replaces Krusader's welcome
    // box and first-run Konfigurator (main.cpp, PaneroFirstStart, D-022)
    nogroup.writeEntry("Version", VERSION);
    nogroup.writeEntry("First Time", false);
    krConfig->sync();

    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
                  QStringLiteral("/panero/"));

    return firstRun;
}

void Krusader::statusBarUpdate(const QString& mess)
{
    // change the message on the statusbar for 5 seconds
    if (statusBar()->isVisible())
        statusBar()->showMessage(mess, 5000);
}

bool Krusader::event(QEvent *e) {
    if(e->type() == QEvent::ApplicationPaletteChange) {
        KrColorCache::getColorCache().refreshColors();
    }
    if (e->type() == QEvent::Resize || e->type() == QEvent::Move || e->type() == QEvent::Show)
        PaneroInstance::setWindowRect(QRect(pos(), size()));
    if (e->type() == QEvent::WindowActivate)
        m_background = false;
    if (e->type() == QEvent::Show || e->type() == QEvent::Hide || e->type() == QEvent::WindowActivate)
        PaneroInstance::setSeen(isVisible() && !m_background);
    return KParts::MainWindow::event(e);
}

// <patch> Moving from Pixmap actions to generic filenames - thanks to Carsten Pfeiffer
void Krusader::setupActions() {
    QAction *bringToTopAct = new QAction(i18n("Bring Main Window to Top"), this);
    actionCollection()->addAction("bring_main_window_to_top", bringToTopAct);
    connect(bringToTopAct, &QAction::triggered, this, &Krusader::moveToTop);

    KrActions::setupActions(this);
    _krActions = new KrActions(this);
    _viewActions = new ViewActions(this, this);
    _listPanelActions = new ListPanelActions(this, this);
    ListPanelActions::markByPatternWins(_viewActions->actSelect);
    _tabActions = new TabActions(this, this);
}

///////////////////////////////////////////////////////////////////////////
//////////////////// implementation of slots //////////////////////////////
///////////////////////////////////////////////////////////////////////////

void Krusader::savePosition() {
    KConfigGroup cfg(krConfig, "Private");
    // (a second window as it opened is smaller than what the user is used to)
    if (size() != m_besideSize) {
        cfg.writeEntry("Start Position", pos());
        cfg.writeEntry("Start Size", size());
    }

    cfg = krConfig->group("Startup");
    MAIN_VIEW->saveSettings(cfg);

    // NOTE: this would save current window state/size, statusbar and settings for each toolbar.
    // We are not using this and saving everything manually because
    // - it does not save window position
    // - window size save/restore does sometimes not work (multi-monitor setup)
    // - saving the statusbar visibility should be independent from window position and restoring it
    //   does not work properly.
    //KConfigGroup cfg = KConfigGroup(&cfg, "MainWindowSettings");
    //saveMainWindowSettings(cfg);
    //statusBar()->setVisible(cfg.readEntry("StatusBar", "Enabled") != "Disabled");

    krConfig->sync();
}

void Krusader::saveSettings() {
    // avoid that information about closed tabs gets saved
    ACTIVE_MNG->delAllClosedTabs();

    // workaround: revert terminal fullscreen mode before saving widget and toolbar visibility
    if (MAIN_VIEW->isTerminalEmulatorFullscreen()) {
        MAIN_VIEW->setTerminalEmulator(false, true);
    }

    KConfigGroup noGroup(krConfig, QString());
    noGroup.writeEntry("Config Version", KrGlobal::sConfigVersion);

    // save toolbar settings
    KConfigGroup cfg(krConfig, "Main Toolbar");
    toolBar()->saveSettings(cfg);

    cfg = krConfig->group("Job Toolbar");
    toolBar("jobToolBar")->saveSettings(cfg);

    cfg = krConfig->group("Actions Toolbar");
    toolBar("actionsToolBar")->saveSettings(cfg);


    if (_navigationDock)
        _navigationDock->saveSettings();

    cfg = krConfig->group("Startup");
    // save toolbar visibility and position
    cfg.writeEntry("State", saveState());
    cfg.writeEntry("Show Hover Details", statusBar()->isVisible());
    cfg.writeEntry("Show menubar", !menuBar()->isHidden());

    // save panel and window settings
    if (cfg.readEntry("Remember Position", _RememberPos))
        savePosition();

    // save the gui components visibility
    if (cfg.readEntry("UI Save Settings", _UiSave)) {
        cfg.writeEntry("Show FN Keys", KrActions::actToggleFnkeys->isChecked());
        cfg.writeEntry("Show Cmd Line", KrActions::actToggleCmdline->isChecked());
        cfg.writeEntry("Show Terminal Emulator", KrActions::actToggleTerminal->isChecked());
    }

    // save popular links
    _popularUrls->save();

    krConfig->sync();
}

void Krusader::closeEvent(QCloseEvent *event)
{
    if (sysTray && !_quit && !qApp->isSavingSession()) {
        // close to tray instead
        event->ignore();
        hide();
        return;
    }

    _quit = false; // in case quit will be aborted
    KParts::MainWindow::closeEvent(event); // (may) quit, continues with queryClose()...
}

void Krusader::showEvent(QShowEvent *event)
{
    const KConfigGroup lookFeelGroup(krConfig, "Look&Feel");
    if (sysTray && !lookFeelGroup.readEntry("Minimize To Tray", _ShowTrayIcon)) {
        // restoring from "start to tray", tray icon is not needed anymore
        sysTray->deleteLater();
    }

    KParts::MainWindow::showEvent(event);
}

bool Krusader::queryClose() {
    if (isStarting)
        return false;

    if (qApp->isSavingSession()) {
        if (PaneroSessionEnd::stopped())
            return false; // unsaved work: the user stays
        // another program may still stop the log-out: Panero goes on until it is ended
        saveSettings();
        return true;
    }

    const KConfigGroup cfg = krConfig->group("Look&Feel");
    const bool confirmExit = cfg.readEntry("Warn On Exit", _WarnOnExit);

    // ask user and wait until all KIO::job operations are terminated. Krusader won't exit before
    // that anyway
    if (!krJobMan->waitForJobs(confirmExit))
        return false;

#ifndef Q_OS_WIN
    // files on their way to a cloud drive: the copy is done, the upload is not
    const PaneroUploads::Answer uploads = PaneroUploads::letFinish(this, PaneroUploads::Before::Quit);
    if (uploads == PaneroUploads::Answer::Cancelled)
        return false;
    PaneroCloud::instance()->setUploadWait(uploads == PaneroUploads::Answer::Anyway ? 0 : 10000);
#endif

    /* First try to close the child windows, because it's the safer
       way to avoid crashes, then close the main window.
       If closing a child is not successful, then we cannot let the
       main window close. */

    for (;;) {
        QWidgetList list = QApplication::topLevelWidgets();
        QWidget *activeModal = QApplication::activeModalWidget();
        QWidget *w = list.at(0);

        if (activeModal &&
                activeModal != this &&
                activeModal != menuBar() &&
                list.contains(activeModal) &&
                !activeModal->isHidden()) {
            w = activeModal;
        } else {
            int i = 1;
            for (; i < list.count(); ++i) {
                w = list.at(i);
                if (!(w && (w == this || w->isHidden() || w == menuBar())))
                    break;
            }

            if (i == list.count())
                w = nullptr;
        }

        if (!w) break;

        const QPointer<QWidget> window(w);
        const bool closed = w->close();
        if (!closed && PaneroClosing::isLater(w)) { // it finishes the file it writes first
            QEventLoop loop;
            QTimer look;
            QElapsedTimer waited;
            waited.start();
            connect(&look, &QTimer::timeout, &loop, [&loop, &waited, window]() {
                if (!window || window->isHidden() || !PaneroClosing::isLater(window) || waited.elapsed() > 60000)
                    loop.quit();
            });
            look.start(50);
            loop.exec();
            if (!window || window->isHidden() || !PaneroClosing::isLater(window))
                continue;
        }
        if (!closed) {
            if (w->inherits("QDialog")) {
                fprintf(stderr, "Failed to close: %s\n", w->metaObject()->className());
            }
            return false;
        }
    }

    acceptClose();
    return true;
}

void Krusader::acceptClose() {
    saveSettings();

    emit shutdown();

    PaneroInstance::leave(); // a start from now on opens a window of its own
}

// the please wait dialog functions
void Krusader::startWaiting(QString msg, int count , bool cancel) {
    plzWait->startWaiting(std::move(msg) , count, cancel);
}

bool Krusader::wasWaitingCancelled() const {
    return plzWait->wasCancelled();
}

void Krusader::stopWait() {
    plzWait->stopWait();
}

void Krusader::updateUserActions() {
    auto *userActionMenu = qobject_cast<KActionMenu *>( KrActions::actUserMenu);
    if (userActionMenu) {
        userActionMenu->menu()->clear();

        userActionMenu->addAction(KrActions::actManageUseractions);
        userActionMenu->addSeparator();
        krUserAction->populateMenu(userActionMenu, nullptr);
        // Panero: no User Actions menu until the user defines one (Tools > Manage
        // User Actions, Settings > Advanced > User Actions) - D-022
        userActionMenu->setVisible(UserAction::userDefinedActions());
    }
}

const char* Krusader::appIconName() {
    if (geteuid())
        return PANERO_APP_ID;
    else
        return PANERO_APP_ID;
}

bool Krusader::quit()
{
    _quit = true; // remember that we want to quit and not close to tray
    return close(); // continues with closeEvent()...
}

void Krusader::moveToTop() {
    if (isHidden())
        show();

    KWindowSystem::forceActiveWindow(winId());
}

void Krusader::openUrl(const QString &text)
{
#ifdef Q_OS_WIN
    const QUrl url = QUrl::fromUserInput(text, QDir::currentPath(), QUrl::AssumeLocalFile);
#else
    const QUrl url = PaneroDriveFilter::urlFromDesktop(text, QDir::currentPath(), QStringLiteral("/run/user/%1/gvfs").arg(getuid()));
#endif
    int tab = ACTIVE_MNG->findTab(url);
    if(tab >= 0)
        ACTIVE_MNG->setActiveTab(tab);
    else if((tab = OTHER_MNG->findTab(url)) >= 0) {
        OTHER_MNG->setActiveTab(tab);
        OTHER_MNG->currentPanel()->view->widget()->setFocus();
    } else
        ACTIVE_MNG->slotNewTab(url);
}

void Krusader::slotGotNewStartup(const KStartupInfoId &id, const KStartupInfoData &data)
{
    Q_UNUSED(id)
    Q_UNUSED(data)
    // This is here to show busy mouse cursor when _other_ applications are launched, not for krusader itself.
    qApp->setOverrideCursor(Qt::BusyCursor);
}

void Krusader::slotGotRemoveStartup(const KStartupInfoId &id, const KStartupInfoData &data)
{
    Q_UNUSED(id)
    Q_UNUSED(data)
    qApp->restoreOverrideCursor();
}

KrView *Krusader::activeView()
{
    return ACTIVE_PANEL->view;
}

AbstractPanelManager *Krusader::activeManager()
{
    return MAIN_VIEW->activeManager();
}

AbstractPanelManager *Krusader::leftManager()
{
    return MAIN_VIEW->leftManager();
}

AbstractPanelManager *Krusader::rightManager()
{
    return MAIN_VIEW->rightManager();
}


void Krusader::setupPaneroToolbarLabels()
{
    // short labels for the text-beside-icon toolbars (menus keep the full texts)
    const QList<QPair<const char *, QString>> labels = {
        {"go_up", i18nc("toolbar", "Up")},
        {"go_home", i18nc("toolbar", "Home")},
        {"std_redisplay", i18nc("toolbar", "Refresh")},
        {"compare", i18nc("toolbar", "Compare")},
        {"pack", i18nc("toolbar", "Compress")},
        {"unpack", i18nc("toolbar", "Extract")},
        {"find", i18nc("toolbar", "Search")},
        {"panero open trash", PANERO_TEXT(i18nc("toolbar", "Open Trash"), i18nc("toolbar", "Open Recycle Bin"))},
        {"panero trash menu", PANERO_TEXT(i18nc("toolbar", "Trash"), i18nc("toolbar", "Recycle Bin"))},
        {"panero toggle navigation", i18nc("toolbar", "Sidebar")},
        {"toggle hidden files", i18nc("toolbar", "Hidden Files")},
        {"view0", i18nc("toolbar", "Details")},
        {"view2", i18nc("toolbar", "Thumbnails")},
        {"panero view colors", i18nc("toolbar", "Quick Settings")},
    };
    for (const auto &label : labels) {
        if (QAction *a = actionCollection()->action(QLatin1String(label.first)))
            a->setIconText(label.second);
    }
    // one segmented Details | Thumbnails control instead of two buttons
    auto *viewMode = new PaneroViewModeAction(actionCollection()->action(QStringLiteral("view0")),
                                              actionCollection()->action(QStringLiteral("view2")), this);
    actionCollection()->addAction(QStringLiteral("panero view mode"), viewMode);
    actionCollection()->addAction(QStringLiteral("panero toolbar spacer"), new PaneroToolBarSpacer(this));
    if (QAction *hidden = actionCollection()->action(QStringLiteral("toggle hidden files"))) {
        // Panero (IC-4): an open eye, pressed while hidden files are shown (the crossed eye
        // read as "hidden" while they were visible)
        if (hidden->icon().isNull())
            hidden->setIcon(Icon(QStringLiteral("view-visible")));
    }
}

void Krusader::restart()
{
    if (!App)
        return;
    // the new process waits until this one is gone; settings and tabs are saved on quit
    // and restored by the new process. --new-window: also when another window is open
    const QString exe = QCoreApplication::applicationFilePath();
    const QString pid = QString::number(QCoreApplication::applicationPid());
    const QMetaObject::Connection next = connect(qApp, &QCoreApplication::aboutToQuit, qApp, [exe, pid]() {
#ifdef Q_OS_WIN
        // (it waits at the start of main())
        QProcess process;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("PANERO_AFTER"), pid);
        process.setProcessEnvironment(environment);
        process.setProgram(exe);
        process.setArguments({QStringLiteral("--new-window")});
        process.startDetached();
#else
        QProcess::startDetached(QStringLiteral("/bin/sh"),
                                {QStringLiteral("-c"),
                                 QStringLiteral("while kill -0 \"$1\" 2>/dev/null; do sleep 0.2; done; exec \"$2\" --new-window"),
                                 QStringLiteral("panero-restart"), pid, exe});
#endif
    });
    // cancelled (a copy that runs, a text that is not saved): the next quit is only a quit
    if (!App->quit())
        disconnect(next);
}

void Krusader::emergencySaveSettings()
{
    // Panero: skip while the main window is still starting up or already
    // being destroyed - saveSettings() needs the panels and toolbars
    if (App && !App->isStarting && MAIN_VIEW) {
        fprintf(stderr, "Emergency saving of settings...\n");
        App->saveSettings();
        fprintf(stderr, "...settings saved.\n");
    }
}

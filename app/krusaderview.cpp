/*
    SPDX-FileCopyrightText: 2000 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2000 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "krusaderview.h"

// QtCore
#include <QDebug>
#include <QList>
#include <QEvent>
// QtGui
#include <QKeyEvent>
#include <QClipboard>
// QtWidgets
#include <QApplication>
#include <QGridLayout>
#include <QMenuBar>
#include <QStatusBar>

#include <KI18n/KLocalizedString>
#include <KXmlGui/KToolBar>
#include <KWidgetsAddons/KToggleAction>

#include "krusader.h"
#include "icon.h"
#include "kractions.h"
#include "krslots.h"
#include "defaults.h"
#include "Panel/listpanel.h"
#include "Panel/listpanelactions.h"
#include "Panel/panelfunc.h"
#include "FileSystem/filesystem.h"
#include "GUI/kcmdline.h"
#include "GUI/kfnkeys.h"
#include "GUI/terminaldock.h"
#include "panelmanager.h"
#include "GUI/profilemanager.h"
#include "Dialogs/percentalsplitter.h"
#include "QuickView/paneroquickviewcontroller.h"
#include "krservices.h"

KrusaderView::KrusaderView(QWidget *parent) : QWidget(parent),
    _fnKeys(nullptr), activeMng(nullptr), leftMng(nullptr), rightMng(nullptr)
{
}

void KrusaderView::start(const KConfigGroup &cfg, bool restoreSettings,
                         const QList<QUrl> &leftTabs, const QList<QUrl> &rightTabs)
{
    ////////////////////////////////
    // make a 1x1 mainLayout, it will auto-expand:
    mainLayout = new QGridLayout(this);
#ifdef Q_OS_WIN
    // Windows: the window frame has no inner border; keep the right panel's
    // rounded card (and its accent outline when active) off the window edge,
    // like the left card is kept off the sidebar by the dock separator
    mainLayout->setContentsMargins(0, 0, 6, 0);
#else
    mainLayout->setContentsMargins(0, 0, 0, 0);
#endif
    mainLayout->setSpacing(0);
    // vertical splitter
    vert_splitter = new QSplitter(this);   // splits between panels and terminal/cmdline
    vert_splitter->setOrientation(Qt::Vertical);
    // horizontal splitter
    horiz_splitter = new PercentalSplitter(vert_splitter);
    (_terminalDock = new TerminalDock(vert_splitter, krApp))->hide();     // create it hidden

    // create a command line thing
    _cmdLine = new KCMDLine(this);

    // add a panel manager for each side of the splitter
    leftMng  = createManager(true);
    rightMng = createManager(false);
    leftMng->setOtherManager(rightMng);
    rightMng->setOtherManager(leftMng);

    // make the left panel focused at program start
    activeMng = leftMng;

    // create the function keys widget
    _fnKeys = new KFnKeys(this, krApp);
    _fnKeys->hide();
    _fnKeys->setWhatsThis(i18n("Function keys allow performing fast "
                              "operations on files."));
    // Panero (D-024): one panel instead of two, remembered across restarts
    _onePanel = KConfigGroup(krConfig, "Panero").readEntry("One Panel", false);
    _fnKeys->setOnePanel(_onePanel);
    updateOnePanelTexts();

    // and insert the whole thing into the main layout... at last
    mainLayout->addWidget(vert_splitter, 0, 0);    //<>
    mainLayout->addWidget(_cmdLine, 1, 0);
    mainLayout->addWidget(_fnKeys, 2, 0);
    mainLayout->activate();

    // get the last saved sizes of the splitter

    QList<int> lst = cfg.readEntry("Splitter Sizes", QList<int>());
    if (lst.count() != 2) {
        lst.clear();
        lst.push_back(100);
        lst.push_back(100);
    } else if (lst[0] < 1 && lst[1] < 1) {
        lst[ 0 ] = 100;
        lst[ 1 ] = 100;
    }

    horiz_splitter->setSizes(lst);

    verticalSplitterSizes = cfg.readEntry("Terminal Emulator Splitter Sizes", QList<int> ());
    if (verticalSplitterSizes.count() != 2 ||
        (verticalSplitterSizes[0] < 1 && verticalSplitterSizes[1] < 1)) {
        verticalSplitterSizes.clear();
        verticalSplitterSizes << 100 << 100;
    }

    leftPanel()->start(leftTabs.isEmpty() ? QUrl::fromLocalFile(QDir::homePath()) : leftTabs.at(0));
    rightPanel()->start(rightTabs.isEmpty() ? QUrl::fromLocalFile(QDir::homePath()) : rightTabs.at(0));

    activePanel()->gui->slotFocusOnMe();  // left starts out active

    for (int i = 1; i < leftTabs.count(); i++)
        leftMng->slotNewTab(leftTabs.at(i), false);

    for (int j = 1; j < rightTabs.count(); j++)
        rightMng->slotNewTab(rightTabs.at(j), false);

    // this is needed so that all tab labels get updated
    leftMng->layoutTabs();
    rightMng->layoutTabs();

    if(restoreSettings) {
        if(leftTabs.isEmpty())
            leftMng->loadSettings(KConfigGroup(&cfg, "Left Tab Bar"));
        if(rightTabs.isEmpty())
            rightMng->loadSettings(KConfigGroup(&cfg, "Right Tab Bar"));
        if (cfg.readEntry("Left Side Is Active", false))
            leftPanel()->slotFocusOnMe();
        else
            rightPanel()->slotFocusOnMe();
    }
    updatePanelVisibility();
}

void KrusaderView::setOnePanel(bool onePanel)
{
    if (_onePanel != onePanel) {
        _onePanel = onePanel;
        KConfigGroup group(krConfig, "Panero");
        group.writeEntry("One Panel", onePanel);
        group.sync();
        if (_fnKeys)
            _fnKeys->setOnePanel(onePanel);
        updateOnePanelTexts();
    }
    updatePanelVisibility();
    if (activePanel())
        activePanel()->gui->slotFocusOnMe();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        fprintf(stderr, "ui: one-panel=%d\n", onePanel ? 1 : 0);
        fflush(stderr);
    }
}

void KrusaderView::updatePanelVisibility()
{
    if (!leftMng || !rightMng || !activeMng || _terminalFullscreen)
        return;
    if (!_onePanel) {
        leftMng->show();
        rightMng->show();
    } else {
        // the active side; the other one only while Quick View shows there (side by side)
        PanelManager *other = inactiveManager();
        activeMng->show();
        other->setVisible(other->overlay() != nullptr);
    }
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        fprintf(stderr, "ui: panels left=%d right=%d\n", leftMng->isVisibleTo(this) ? 1 : 0, rightMng->isVisibleTo(this) ? 1 : 0);
        fflush(stderr);
    }
}

void KrusaderView::updateOnePanelTexts()
{
    // F5/F6 ask for a folder in one-panel mode (ListPanelFunc::copyFiles)
    ListPanelActions *actions = krApp ? krApp->listPanelActions() : nullptr;
    if (!actions)
        return;
    actions->actCopyF5->setText(_onePanel ? i18n("Copy to Folder…") : i18n("Copy to Other Panel"));
    actions->actMoveF6->setText(_onePanel ? i18n("Move to Folder...") : i18n("Move to Other Panel"));
    actions->actCopyF5->setToolTip(_onePanel ? i18n("Copy the files to a folder you choose.") : i18n("Copy file from one panel to the other."));
    actions->actMoveF6->setToolTip(_onePanel ? i18n("Move the files to a folder you choose.") : i18n("Move file from one panel to the other."));
}

void KrusaderView::updateGUI(const KConfigGroup &cfg)
{
    if (!cfg.readEntry("Show Cmd Line", _ShowCmdline)) {
        cmdLine()->hide();
        KrActions::actToggleCmdline->setChecked(false);
    } else {
        cmdLine()->show();
        KrActions::actToggleCmdline->setChecked(true);
    }
    // update the Fn bar to the shortcuts selected by the user
    fnKeys()->updateShortcuts();
    if (!cfg.readEntry("Show FN Keys", _ShowFNkeys)) {
        fnKeys()->hide();
        KrActions::actToggleFnkeys->setChecked(false);
    } else {
        fnKeys()->show();
        KrActions::actToggleFnkeys->setChecked(true);
    }
    // set vertical mode
    if (cfg.readEntry("Vertical Mode", false)) {
        toggleVerticalMode();
    }
    if (cfg.readEntry("Show Terminal Emulator", _ShowTerminalEmulator)) {
        setTerminalEmulator(true);   // create konsole_part
    };
}

void KrusaderView::setPanelSize(bool leftPanel, int percent)
{
    QList<int> panelSizes = horiz_splitter->sizes();
    int totalSize = panelSizes[0] + panelSizes[1];

    if (horiz_splitter->widget(0) == (leftPanel ? leftMng : rightMng)) {
        panelSizes[0] = totalSize * percent / 100;
        panelSizes[1] = totalSize * (100 - percent) / 100;
    } else { // == RIGHT_PANEL
        panelSizes[0] = totalSize * (100 - percent) / 100;
        panelSizes[1] = totalSize * percent / 100;
    }

    horiz_splitter->setSizes(panelSizes);
}

PanelManager *KrusaderView::createManager(bool left)
{
    auto *panelManager = new PanelManager(horiz_splitter, krApp, left);
    connect(panelManager, &PanelManager::draggingTab, this, &KrusaderView::draggingTab);
    connect(panelManager, &PanelManager::draggingTabFinished, this, &KrusaderView::draggingTabFinished);
    connect(panelManager, &PanelManager::pathChanged, this, &KrusaderView::slotPathChanged);
    connect(panelManager, &PanelManager::setActiveManager, this, &KrusaderView::slotSetActiveManager);

    return panelManager;
}

void KrusaderView::updateCurrentActivePath()
{
    const QString path = activePanel()->gui->lastLocalPath();

    _cmdLine->setCurrent(path);
    // Panero (UX-16): F5/F6 say where they copy or move to
    if (ListPanel *other = activePanel()->gui->otherPanel()->gui) {
        const QString target = other->virtualPath().toDisplayString(QUrl::PreferLocalFile);
        if (QAction *copy = krApp->listPanelActions()->actCopyF5)
            copy->setToolTip(i18n("Copy to %1", target));
        if (QAction *move = krApp->listPanelActions()->actMoveF6)
            move->setToolTip(i18n("Move to %1", target));
    }
    // Panero: the key bar says "Delete" where F8 cannot move to the Trash (RL-1, D-045 B16)
    if (activePanel()->func && activePanel()->func->files())
        _fnKeys->setTrashAvailable(activePanel()->func->files()->canMoveToTrash(QStringList()));
    emit activeLocationChanged(activePanel()->virtualPath(), activePanel()->gui->isLeft());
    KConfigGroup cfg = krConfig->group("General");
    if (_terminalDock->isInitialised() && cfg.readEntry("Send CDs", _SendCDs)) {
        _terminalDock->sendCd(path);
    }
}

KrPanel *KrusaderView::activePanel() const
{
    // active manager might not be set yet
    return activeMng ? activeMng->currentPanel() : nullptr;
}

ListPanel *KrusaderView::leftPanel() const { return leftMng->currentPanel()->gui; }

ListPanel *KrusaderView::rightPanel() const { return rightMng->currentPanel()->gui; }

// updates the command line whenever current panel or its path changes
void KrusaderView::slotPathChanged(ListPanel *listPanel)
{
    if (listPanel == activePanel()) {
        updateCurrentActivePath();
    }
}

int KrusaderView::getFocusCandidates(QVector<QWidget*> &widgets)
{
    activePanel()->gui->getFocusCandidates(widgets);
    if(_terminalDock->isTerminalVisible())
        widgets << _terminalDock;
    if(_cmdLine->isVisible())
        widgets << _cmdLine;

    for(int i = 0; i < widgets.count(); i++) {
        if(widgets[i] == focusWidget() || widgets[i]->focusWidget() == focusWidget())
            return i;
    }
    return -1;
}

void KrusaderView::focusUp()
{
    qDebug() << "focus UP";
    QVector<QWidget*> widgets;
    int currentFocus = getFocusCandidates(widgets);

    if(currentFocus < 0)
        return;
    currentFocus--;

    if(currentFocus >= 0 && currentFocus < widgets.count())
        widgets[currentFocus]->setFocus();
}

void KrusaderView::focusDown()
{
    qDebug() << "focus DOWN";
    QVector<QWidget*> widgets;
    int currentFocus = getFocusCandidates(widgets);

    if(currentFocus < 0)
        return;
    currentFocus++;

    if(currentFocus < widgets.count())
        widgets[currentFocus]->setFocus();
}

void KrusaderView::cmdLineFocus()    // command line receives keyboard focus
{
    _cmdLine->setFocus();
}

void KrusaderView::cmdLineUnFocus()   // return focus to the active panel
{
    activePanel()->gui->slotFocusOnMe();
}

// Tab - switch focus
void KrusaderView::panelSwitch()
{
    // Panero: one panel: there is no other panel to switch to (Quick View takes Tab itself)
    if (_onePanel && !inactiveManager()->isVisible())
        return;
    activePanel()->otherPanel()->gui->slotFocusOnMe();
}

void KrusaderView::slotSetActiveManager(PanelManager *manager)
{
    activeMng = manager;
    updateCurrentActivePath();
    updatePanelVisibility(); // one panel: the active side is the one shown
}

void KrusaderView::swapSides()
{
    if (auto *quickView = PaneroQuickViewController::instance())
        quickView->close();
    QList<int> lst = horiz_splitter->sizes();

    horiz_splitter->addWidget(leftMng);

    int old = lst[ 0 ];
    lst[ 0 ] = lst [ 1 ];
    lst[ 1 ] = old;

    horiz_splitter->setSizes(lst);

    PanelManager *tmpMng = leftMng;
    leftMng = rightMng;
    rightMng = tmpMng;

    leftMng->setLeft(true);
    rightMng->setLeft(false);

    leftPanel()->updateGeometry();
    rightPanel()->updateGeometry();
}

void KrusaderView::setQuickViewLayout(PanelManager *source)
{
    if (source) {
        m_quickViewRestoreState = horiz_splitter->saveState();
        m_quickViewRestoreSizes = horiz_splitter->sizes();
        m_quickViewRestoreOrientation = horiz_splitter->orientation();
        horiz_splitter->setOrientation(Qt::Horizontal);
        horiz_splitter->insertWidget(horiz_splitter->isRightToLeft() ? 1 : 0, source);
        // A hidden panel reports zero width. Both sides need room for the
        // temporary preview, even when the source is the only visible panel.
        if (m_quickViewRestoreSizes.contains(0))
            horiz_splitter->setSizes({1, 1});
    } else if (!m_quickViewRestoreState.isEmpty()) {
        horiz_splitter->insertWidget(0, leftMng);
        // Restore the splitter's stored sizes, including hidden panels. Its
        // sizes() array alone would collapse any panel that was hidden.
        horiz_splitter->restoreState(m_quickViewRestoreState);
        m_quickViewRestoreState.clear();
        m_quickViewRestoreSizes.clear();
    }
}

void KrusaderView::takeOverlay(QObject *owner, const std::function<void()> &close)
{
    if (m_overlayOwner && m_overlayOwner != owner && m_overlayClose) {
        const std::function<void()> previous = m_overlayClose;
        m_overlayOwner = nullptr;
        m_overlayClose = nullptr;
        previous();
    }
    m_overlayOwner = owner;
    m_overlayClose = close;
}

void KrusaderView::releaseOverlay(QObject *owner)
{
    if (m_overlayOwner == owner) {
        m_overlayOwner = nullptr;
        m_overlayClose = nullptr;
    }
}

void KrusaderView::setTerminalEmulator(bool show, bool fullscreen)
{
    qDebug() << "show=" << show << " fullscreen=" << fullscreen;

    static bool fnKeysShown = true; // first time init. should be overridden
    static bool cmdLineShown = true;
    static bool statusBarShown = true;
    static bool mainToolBarShown = true;
    static bool jobToolBarShown = true;
    static bool actionToolBarShown = true;
    static bool menuBarShown = true;
    static bool terminalEmulatorShown = true;

    if (show) {
        if (fullscreen) {
            // save what is shown
            fnKeysShown = !_fnKeys->isHidden();
            cmdLineShown = !_cmdLine->isHidden();
            statusBarShown = !krApp->statusBar()->isHidden();
            mainToolBarShown = !krApp->toolBar()->isHidden();
            jobToolBarShown = !krApp->toolBar("jobToolBar")->isHidden();
            actionToolBarShown = !krApp->toolBar("actionToolBar")->isHidden();
            menuBarShown = !krApp->menuBar()->isHidden();
            terminalEmulatorShown = _terminalDock->isTerminalVisible();
        }

        if(!_terminalDock->isTerminalVisible()) {
            // show terminal
            const bool isInitialized = _terminalDock->initialise();
            if (!isInitialized) {
                _terminalDock->hide();
                KrActions::actToggleTerminal->setChecked(false);
                return;
            }

            _terminalDock->show();
            _terminalDock->setFocus();
            updateCurrentActivePath();
            KrActions::actToggleTerminal->setChecked(true);
        } else if (fullscreen) {
            // save current terminal size before going to fullscreen
            verticalSplitterSizes = vert_splitter->sizes();
        }

        if (fullscreen) {
            // hide everything else
            _terminalFullscreen = true;
            leftMng->hide();
            rightMng->hide();
            _fnKeys->hide();
            _cmdLine->hide();
            krApp->statusBar()->hide();
            krApp->toolBar()->hide();
            krApp->toolBar("jobToolBar")->hide();
            krApp->toolBar("actionToolBar")->hide();
            krApp->menuBar()->hide();
            // fix showing nothing if terminal is open but splitter widget size is zero
            vert_splitter->setSizes(QList<int>() << 0 << vert_splitter->height());
        } else {
            vert_splitter->setSizes(verticalSplitterSizes);
        }
    } else { // hide
        const bool isFullscreen = isTerminalEmulatorFullscreen();
        if (!(fullscreen && terminalEmulatorShown)) {
            // hide terminal emulator
            activePanel()->gui->slotFocusOnMe();
            if (_terminalDock->isTerminalVisible() && !isFullscreen) {
                verticalSplitterSizes = vert_splitter->sizes();
            }
            _terminalDock->hide();
            KrActions::actToggleTerminal->setChecked(false);
        } else {
            // not fullscreen anymore but terminal is still visible
            vert_splitter->setSizes(verticalSplitterSizes);
        }
        if (isFullscreen) {
            // restore: unhide everything that was hidden before
            _terminalFullscreen = false;
            updatePanelVisibility(); // both panels, or the active one (one-panel mode)
            if (fnKeysShown) _fnKeys->show();
            if (cmdLineShown) _cmdLine->show();
            if (statusBarShown) krApp->statusBar()->show();
            if (mainToolBarShown) krApp->toolBar()->show();
            if (jobToolBarShown) krApp->toolBar("jobToolBar")->show();
            if (actionToolBarShown) krApp->toolBar("actionToolBar")->show();
            if (menuBarShown) krApp->menuBar()->show();
        }
    }
}

void KrusaderView::focusTerminalEmulator()
{
    if (_terminalDock->isTerminalVisible())
        _terminalDock->setFocus();
}

void KrusaderView::toggleFullScreenTerminalEmulator()
{
    setTerminalEmulator(!isTerminalEmulatorFullscreen(), true);
}

bool KrusaderView::isTerminalEmulatorFullscreen() {
    // Panero: a flag - in one-panel mode a hidden panel is normal
    return _terminalFullscreen;
}

void KrusaderView::profiles(const QString& profileName)
{
    ProfileManager profileManager("Panel", this);
    profileManager.hide();
    connect(&profileManager, &ProfileManager::saveToProfile, this, &KrusaderView::savePanelProfiles);
    connect(&profileManager, &ProfileManager::loadFromProfile, this, &KrusaderView::loadPanelProfiles);
    if (profileName.isEmpty())
        profileManager.profilePopup();
    else
        profileManager.loadProfile(profileName);
}

void KrusaderView::loadPanelProfiles(const QString& group)
{
    KConfigGroup ldg(krConfig, group);
    leftMng->loadSettings(KConfigGroup(&ldg, "Left Tabs"));
    rightMng->loadSettings(KConfigGroup(&ldg, "Right Tabs"));
    if (ldg.readEntry("Left Side Is Active", true))
        leftPanel()->slotFocusOnMe();
    else
        rightPanel()->slotFocusOnMe();
}

void KrusaderView::savePanelProfiles(const QString& group)
{
    KConfigGroup svr(krConfig, group);

    svr.writeEntry("Vertical Mode", m_quickViewRestoreSizes.isEmpty() ? isVertical() : m_quickViewRestoreOrientation == Qt::Vertical);
    svr.writeEntry("Left Side Is Active", activePanel()->gui->isLeft());
    leftMng->saveSettings(KConfigGroup(&svr, "Left Tabs"), false);
    rightMng->saveSettings(KConfigGroup(&svr, "Right Tabs"), false);
}

void KrusaderView::toggleVerticalMode()
{
    if (auto *quickView = PaneroQuickViewController::instance())
        quickView->close();
    if (horiz_splitter->orientation() == Qt::Vertical) {
        horiz_splitter->setOrientation(Qt::Horizontal);
        KrActions::actVerticalMode->setText(i18n("Vertical Mode"));
        KrActions::actVerticalMode->setIcon(Icon("view-split-top-bottom"));
    } else {
        horiz_splitter->setOrientation(Qt::Vertical);
        KrActions::actVerticalMode->setText(i18n("Horizontal Mode"));
        KrActions::actVerticalMode->setIcon(Icon("view-split-left-right"));
    }
}

void KrusaderView::saveSettings(KConfigGroup &cfg)
{
    const QList<int> lst = m_quickViewRestoreSizes.isEmpty() ? horiz_splitter->sizes() : m_quickViewRestoreSizes;
    cfg.writeEntry("Splitter Sizes", lst);
    QList<int> vertSplitterSizes = _terminalDock->isVisible() && !isTerminalEmulatorFullscreen()
                                   // fix sizes() not returning correct values on fullscreen+shutdown
                                   && vert_splitter->sizes().first() != 0 ?
                                       vert_splitter->sizes() : verticalSplitterSizes;
    cfg.writeEntry("Terminal Emulator Splitter Sizes", vertSplitterSizes);
    cfg.writeEntry("Vertical Mode", m_quickViewRestoreSizes.isEmpty() ? isVertical() : m_quickViewRestoreOrientation == Qt::Vertical);
    cfg.writeEntry("Left Side Is Active", activePanel()->gui->isLeft());
    leftMng->saveSettings(KConfigGroup(&cfg, "Left Tab Bar"), true);
    rightMng->saveSettings(KConfigGroup(&cfg, "Right Tab Bar"), true);
}

bool KrusaderView::cursorIsOnOtherSide(PanelManager *of, const QPoint &globalPos)
{
    int border = -1;
    int pos = -1;

    const bool horizontal = horiz_splitter->orientation() == Qt::Horizontal;
    const bool first = horiz_splitter->widget(horizontal && horiz_splitter->isRightToLeft() ? 1 : 0) == of;
    if (horizontal) {
        pos = globalPos.x();
        if (first)
            border = of->mapToGlobal(QPoint(of->width(), 0)).x();
        else
            border = of->mapToGlobal(QPoint(0, 0)).x();
    } else {
        pos = globalPos.y();
        if(of == leftMng)
            border = leftMng->mapToGlobal(QPoint(0, leftMng->height())).y();
        else
            border = rightMng->mapToGlobal(QPoint(0, 0)).y();
    }

    return first ? pos > border : pos < border;
}

void KrusaderView::draggingTab(PanelManager *from, QMouseEvent *e)
{
    QString icon;
    if (horiz_splitter->orientation() == Qt::Horizontal)
        icon = (horiz_splitter->widget(horiz_splitter->isRightToLeft() ? 1 : 0) == from) ? "arrow-right" : "arrow-left";
    else
        icon = (from == leftMng) ? "arrow-down" : "arrow-up";

    QCursor cursor(Icon(icon).pixmap(22));

    if (cursorIsOnOtherSide(from, e->globalPos())) {
        if(!qApp->overrideCursor())
            qApp->setOverrideCursor(cursor);
    } else
        qApp->restoreOverrideCursor();
}

void KrusaderView::draggingTabFinished(PanelManager *from, QMouseEvent *e)
{
    qApp->restoreOverrideCursor();

    if (cursorIsOnOtherSide(from, e->globalPos()))
        from->moveTabToOtherSide();
}


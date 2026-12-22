/*
    SPDX-FileCopyrightText: 2000 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2000 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef KRUSADERVIEW_H
#define KRUSADERVIEW_H

// QtCore
#include <QEvent>
// QtWidgets
#include <QGridLayout>
#include <QLayout>
#include <QByteArray>
#include <QPointer>
#include <QPushButton>
#include <QSplitter>
#include <QWidget>

#include <functional>

#include "krglobal.h"

class PanelManager;
class ListPanel;
class KFnKeys;
class KCMDLine;
class TerminalDock;

class KrusaderView : public QWidget
{
    Q_OBJECT

public:
    explicit KrusaderView(QWidget *parent = nullptr);

signals:
    /// The active panel changed or navigated (Panero navigation sidebar follows it).
    void activeLocationChanged(const QUrl &url, bool leftPanel);
public:
    ~KrusaderView() override = default;
    void start(const KConfigGroup &cfg, bool restoreSettings, const QList<QUrl> &leftTabs, const QList<QUrl> &rightTabs);
    void updateGUI(const KConfigGroup &cfg);
    void saveSettings(KConfigGroup &cfg);
    void cmdLineFocus();  // command line receives keyboard focus
    void cmdLineUnFocus();// return focus from command line to active panel

    bool isLeftActive() const { return leftMng == activeMng; }

    // used by krGlobal macros
    PanelManager *activeManager() const { return activeMng; }
    PanelManager *inactiveManager() const { return activeMng == leftMng ? rightMng : leftMng; }
    PanelManager *leftManager() const { return leftMng; }
    PanelManager *rightManager() const { return rightMng; }
    KrPanel *activePanel() const;
    ListPanel *leftPanel() const;
    ListPanel *rightPanel() const;

    KFnKeys *fnKeys() const { return _fnKeys; }
    KCMDLine *cmdLine() const { return _cmdLine; }
    TerminalDock *terminalDock() const { return _terminalDock; }
    bool isVertical() const {
        return horiz_splitter != nullptr ? horiz_splitter->orientation() == Qt::Vertical : false;
    }
    void swapSides();
    void setPanelSize(bool leftPanel, int percent);
    bool isTerminalEmulatorFullscreen();

    /// Panero (D-024): one panel instead of two. Only the active side is shown
    /// (with its tabs and drive bar); the other one appears beside it while Quick
    /// View shows there. Remembered ("Panero" / "One Panel").
    bool isOnePanel() const { return _onePanel; }
    void setOnePanel(bool onePanel);
    /// Shows or hides the panels for the current mode (after the active side,
    /// Quick View or the full-screen terminal changed).
    void updatePanelVisibility();
    /// Temporarily places the active file list on the left of Quick View.
    /// A null source restores the ordinary split and panel order.
    void setQuickViewLayout(PanelManager *source);
    /// One tool covers a panel at a time (Quick View, Duplicates): @p owner takes
    /// the overlay; the previous owner's @p close runs first, so it restores the
    /// layout before the new one changes it.
    void takeOverlay(QObject *owner, const std::function<void()> &close);
    /// @p owner closed its overlay itself.
    void releaseOverlay(QObject *owner);

public slots:
    void slotSetActiveManager(PanelManager *manager);
    void slotPathChanged(ListPanel *listPanel);
    // Tab - switch focus
    void panelSwitch();
    void toggleVerticalMode();

    void setTerminalEmulator(bool show, bool fullscreen = false);
    void focusTerminalEmulator();
    void toggleFullScreenTerminalEmulator();

    void focusUp();
    void focusDown();

    void profiles(const QString& profileName = QString());
    void loadPanelProfiles(const QString& group);
    void savePanelProfiles(const QString& group);

    void draggingTab(PanelManager *from, QMouseEvent *e);
    void draggingTabFinished(PanelManager *from, QMouseEvent *e);

private:
    int getFocusCandidates(QVector<QWidget*> &widgets);
    bool cursorIsOnOtherSide(PanelManager *of, const QPoint &globalPos);
    PanelManager *createManager(bool left);
    void updateCurrentActivePath();
    void updateOnePanelTexts();

    KFnKeys *_fnKeys;            // function keys
    KCMDLine *_cmdLine;          // command line widget
    TerminalDock *_terminalDock; // docking widget for terminal emulator
    QSplitter *horiz_splitter, *vert_splitter;
    QList<int> verticalSplitterSizes;
    QByteArray m_quickViewRestoreState;
    QPointer<QObject> m_overlayOwner;
    std::function<void()> m_overlayClose;
    QList<int> m_quickViewRestoreSizes;
    Qt::Orientation m_quickViewRestoreOrientation = Qt::Horizontal;
    PanelManager *activeMng, *leftMng, *rightMng; // saving them for panel swaps
    QGridLayout *mainLayout, *terminal_layout;
    bool _onePanel = false;
    bool _terminalFullscreen = false;
};

#endif

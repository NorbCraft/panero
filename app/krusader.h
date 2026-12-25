/*
    SPDX-FileCopyrightText: 2000 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2000 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef KRUSADER_H
#define KRUSADER_H

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "krmainwindow.h"

// QtCore
#include <QCommandLineParser>
#include <QEvent>
#include <QPointer>
#include <QStringList>
#include <QTimer>
// QtGui
#include <QHideEvent>
#include <QMoveEvent>
#include <QResizeEvent>
#include <QShowEvent>
// QtWidgets
#include <QAction>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KConfigWidgets/KStandardAction>
#include <KNotifications/KStatusNotifierItem>
#include <KParts/MainWindow>

class KStartupInfoData;
class KStartupInfoId;

class KrusaderStatus;
class PaneroNavigationDock;
class KrPleaseWaitHandler;
class PopularUrls;
class ViewActions;
class ListPanelActions;
class TabActions;
class KrView;

/**
 * @brief The main window of this file manager
 */
class Krusader : public KParts::MainWindow, public KrMainWindow
{
    Q_OBJECT

public:
    explicit Krusader(const QCommandLineParser &parser);
    ~Krusader() override;

    void setTray(bool forceCreation = false);

    // KrMainWindow implementation
    QWidget *widget() override {
        return this;
    }
    KrView *activeView() override;
    ViewActions *viewActions() override {
        return _viewActions;
    }
    KActionCollection *actions() override {
        return actionCollection();
    }
    AbstractPanelManager *activeManager() override;
    AbstractPanelManager *leftManager() override;
    AbstractPanelManager *rightManager() override;
    PopularUrls *popularUrls() override {
        return _popularUrls;
    }
    KrActions *krActions() override {
        return _krActions;
    }
    ListPanelActions *listPanelActions() override {
        return _listPanelActions;
    }
    TabActions *tabActions() override {
        return _tabActions;
    }
    void plugActionList(const char *name, QList<QAction*> &list) override {
        KParts::MainWindow::plugActionList(name, list);
    }

    /**
     * Icon name that depends on whether krusader runs with root-privileges or not
     *
     * @return icon name
     */
    static const char* appIconName();

    /**
     * Save the settings of the running main window, if any. Called on a crash
     * (KCrash emergency save) and when SIGTERM/SIGHUP/SIGINT is received.
     */
    static void emergencySaveSettings();
    /// Panero: quit and start again once this process has exited (appearance changes)
    static void restart();

public slots:
    /// Closes the window and ends Panero; false when something kept it open.
    bool quit();
    void moveToTop();
    void statusBarUpdate(const QString& mess);
    // in use by Krusader only
    void saveSettings();
    void savePosition();
    void updateUserActions();

protected slots:
    void slotGotNewStartup(const KStartupInfoId &id, const KStartupInfoData &data);
    void slotGotRemoveStartup(const KStartupInfoId &id, const KStartupInfoData &data);

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;
    bool queryClose() override;
    void setupActions();
    bool versionControl();  // handle version differences in krusaderrc
    bool event(QEvent *) override;

public:
    /// The folder of the command line (a path, also relative, or a URL) in a tab.
    void openUrl(const QString &text);

    static Krusader *App;       // a kApp style pointer
    PopularUrls *_popularUrls; // holds a sorted list of the most popular urls visited

    // the internal progress bar variales + functions
    KrPleaseWaitHandler* plzWait;
    void startWaiting(QString msg = "Please Wait", int count = 0 , bool cancel = false);
    void stopWait();
    bool wasWaitingCancelled() const;

signals:
    void changeMessage(QString);
    // emitted when we are about to quit
    void shutdown();

private:
    void acceptClose();

private:
    KrActions *_krActions;
    ViewActions *_viewActions;
    ListPanelActions *_listPanelActions;
    TabActions *_tabActions;
    QPointer<KStatusNotifierItem> sysTray;
    QSize m_besideSize; ///< Panero: of a second window, as it opened
    bool m_background = false; ///< Panero: started without being asked for, and not looked at yet
    bool         isStarting;
    bool        _quit;

    PaneroNavigationDock *_navigationDock = nullptr; ///< Panero: pins + folder tree sidebar
    void setupPaneroToolbarLabels();
};


// main modules
#define krApp        Krusader::App

#endif

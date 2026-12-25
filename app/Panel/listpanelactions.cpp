/*
    SPDX-FileCopyrightText: 2010 Jan Lepper <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2010-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "listpanelactions.h"
#include "../panerowording.h"

#include "listpanel.h"
#include "panelfunc.h"
#include "PanelView/krviewfactory.h"
#include "../krmainwindow.h"
#include "../Dialogs/krdialogs.h"
#include "../icon.h"

// QtWidgets
#include <QActionGroup>
#include <QApplication>
#include <QShortcutEvent>

#include <KI18n/KLocalizedString>
#include <KXmlGui/KActionCollection>


/**
 * On layouts where "=" is unshifted (US), the key press Ctrl++ (Mark by Pattern) is also
 * Ctrl+Shift+= (Show This Folder in the Other Panel). Qt then calls the shortcut ambiguous and sends it,
 * flagged as such, to one of the two actions, which triggers nothing (KDE shows a
 * note). This application-wide filter lets @p winner trigger instead.
 */
class PaneroShortcutWinner : public QObject
{
public:
    PaneroShortcutWinner(QAction *winner, const QKeySequence &own, const QKeySequence &partner)
        : QObject(winner), m_winner(winner), m_own(own), m_partner(partner)
    {
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() != QEvent::Shortcut || !qobject_cast<QAction *>(watched))
            return false;
        const auto *shortcut = static_cast<QShortcutEvent *>(event);
        if (!shortcut->isAmbiguous() || !m_winner->shortcuts().contains(m_own))
            return false;
        if (watched != m_winner && shortcut->key() != m_partner)
            return false;
        if (m_winner->isEnabled())
            m_winner->trigger();
        return true;
    }

private:
    QAction *m_winner;
    QKeySequence m_own, m_partner;
};

void ListPanelActions::markByPatternWins(QAction *markByPattern)
{
    qApp->installEventFilter(new PaneroShortcutWinner(markByPattern, QKeySequence(Qt::CTRL + Qt::Key_Plus),
                                                      QKeySequence(Qt::CTRL + Qt::SHIFT + Qt::Key_Equal)));
}

ListPanelActions::ListPanelActions(QObject *parent, KrMainWindow *mainWindow) :
        ActionsBase(parent, mainWindow)
{
    // set view type
    auto *group = new QActionGroup(this);
    group->setExclusive(true);
    QList<KrViewInstance*> views = KrViewFactory::registeredViews();
    for(int i = 0; i < views.count(); i++) {
        KrViewInstance *inst = views[i];
        QAction *action = new QAction(Icon(inst->iconName()), inst->description(), group);
        action->setCheckable(true);
        connect(action, &QAction::triggered, this, [=] {setView(inst->id());});
        _mainWindow->actions()->addAction("view" + QString::number(i), action);
        _mainWindow->actions()->setDefaultShortcut(action, inst->shortcut());
        setViewActions.insert(inst->id(), action);
    }

    // standard actions
    actHistoryBackward = stdAction(KStandardAction::Back, _func, SLOT(historyBackward()));
    actHistoryForward = stdAction(KStandardAction::Forward, _func, SLOT(historyForward()));
    //FIXME: second shortcut for up: see actDirUp
    //   KStandardAction::up( this, SLOT(dirUp()), actionCollection )->setShortcut(Qt::Key_Backspace);
    /* Shortcut disabled because of the Terminal Emulator bug. */
    actDirUp = stdAction(KStandardAction::Up, _func, SLOT(dirUp()));
    actHome = stdAction(KStandardAction::Home, _func, SLOT(home()));

    actCut = stdAction(KStandardAction::Cut, _func, SLOT(cut()));
    actCut->setText(i18n("Cut"));
    // removing alternative shift+del shortcut, it is used for the alternative delete files action
    QList<QKeySequence> cutShortcuts = actCut->shortcuts();
    cutShortcuts.removeAll(QKeySequence(Qt::SHIFT | Qt::Key_Delete));
    _mainWindow->actions()->setDefaultShortcuts(actCut, cutShortcuts);
    actCopy = stdAction(KStandardAction::Copy, _func, SLOT(copyToClipboard()));
    actCopy->setText(i18n("Copy"));
    actPaste = stdAction(KStandardAction::Paste, _func, SLOT(pasteFromClipboard()));
    actPaste->setText(i18n("Paste"));

    // Fn keys
    actRenameF2 = action(i18n("Rename"), "edit-rename", Qt::Key_F2, _func, SLOT(rename()) , "F2_Rename");
    actViewFileF3 = action(i18n("View File"), "document-preview", Qt::Key_F3, _func, SLOT(view()), "F3_View");
    actEditFileF4 = action(i18n("Edit File"), "document-edit", Qt::Key_F4, _func, SLOT(editFile()), "F4_Edit");
    actNewFileShiftF4 = action(i18n("&New Text File…"), "document-new", Qt::SHIFT + Qt::Key_F4, _func, SLOT(askEditFile()), "edit_new_file");
    actCopyF5 = action(i18n("Copy to Other Panel"), "edit-copy", Qt::Key_F5, _func, SLOT(copyFiles()) , "F5_Copy");
    actMoveF6 = action(i18n("Move to Other Panel"), "edit-move", Qt::Key_F6, _func, SLOT(moveFiles()) , "F6_Move");
    actCopyDelayedF5 = action(i18n("Copy Later…"), nullptr, Qt::SHIFT + Qt::Key_F5, _func, SLOT(copyFilesDelayed()) , "F5_Copy_Queue");
    actMoveDelayedShiftF6 = action(i18n("Move Later…"), nullptr, Qt::SHIFT + Qt::Key_F6, _func, SLOT(moveFilesDelayed()) , "F6_Move_Queue");
    actNewFolderF7 = action(i18n("New Folder…"), "folder-new", Qt::Key_F7, _func, SLOT(mkdir()) , "F7_Mkdir");
    actDeleteF8 = action(PANERO_TEXT(i18n("Move to Trash"), i18n("Move to Recycle Bin")), "user-trash", Qt::Key_F8, _func, SLOT(defaultDeleteFiles()) , "F8_Delete");
    actTerminalF9 = action(i18n("Open Terminal Here"), "utilities-terminal", Qt::Key_F9, _func, SLOT(terminal()) , "F9_Terminal");
    action(i18n("View Another File…"), nullptr, Qt::SHIFT + Qt::Key_F3, _func, SLOT(viewDlg()), "F3_ViewDlg");

    // file operations
    // Panero: Shift+F10 is the conventional context-menu key and also opens it
    QAction *actRightClickMenu = action(i18n("Right-click Menu"), nullptr, Qt::Key_Menu, _gui, SLOT(rightclickMenu()), "rightclick menu");
    _mainWindow->actions()->setDefaultShortcuts(actRightClickMenu,
        {QKeySequence(Qt::Key_Menu), QKeySequence(Qt::SHIFT + Qt::Key_F10)});
    actProperties = action(i18n("&Properties…"), "document-properties", Qt::ALT + Qt::Key_Return, _func, SLOT(properties()), "properties");
    actCompDirs = action(i18n("Mark &Differences"), "kr_comparedirs", Qt::ALT + Qt::SHIFT + Qt::Key_C, _gui, SLOT(compareDirs()), "compare dirs");
    actCalculate = action(i18n("Calculate Folder &Sizes"), "accessories-calculator", 0, _func, SLOT(calcSpace()), "calculate");
    actPack = action(i18n("Comp&ress…"), "archive-insert", Qt::ALT + Qt::SHIFT + Qt::Key_P, _func, SLOT(pack()), "pack");
    actUnpack = action(i18n("E&xtract…"), "archive-extract", Qt::ALT + Qt::SHIFT + Qt::Key_U, _func, SLOT(unpack()), "unpack");
#ifdef Q_OS_WIN
    // Panero (Windows): also Total Commander's Alt+F5 / Alt+F9
    _mainWindow->actions()->setDefaultShortcuts(actPack, {QKeySequence(Qt::ALT + Qt::SHIFT + Qt::Key_P), QKeySequence(Qt::ALT + Qt::Key_F5)});
    _mainWindow->actions()->setDefaultShortcuts(actUnpack, {QKeySequence(Qt::ALT + Qt::SHIFT + Qt::Key_U), QKeySequence(Qt::ALT + Qt::Key_F9)});
#endif
    actCreateChecksum = action(i18n("Create Checksum…"), "document-edit-sign", 0, _func, SLOT(createChecksum()), "create checksum");
    actMatchChecksum = action(i18n("Verify Checksum…"), "document-edit-decrypt-verify", 0, _func, SLOT(matchChecksum()), "match checksum");
    action(i18n("New Symlink…"), nullptr, Qt::CTRL + Qt::ALT + Qt::Key_S, _func, SLOT(krlink()), "new symlink");
    // Panero (D-024): the links left the right-click menu; File > Links has all three
    action(i18n("New Hardlink…"), nullptr, 0, _func, SLOT(krlinkHard()), "new hardlink");
    action(i18n("Redirect Link…"), nullptr, 0, _func, SLOT(redirectLink()), "redirect link");
    actTest = action(i18n("T&est Archive"), "archive-extract", Qt::ALT + Qt::SHIFT + Qt::Key_E, _func, SLOT(testArchive()), "test archives");
    QAction *actAlternativeDelete = action(i18n("Delete Permanently"), "edit-delete", Qt::Key_Delete + Qt::CTRL, _func, SLOT(alternativeDeleteFiles()), "alternative delete");
    // Panero (D-024): Shift+Del deletes permanently (after asking), as in the other file
    // managers - the right-click menu has no Delete entry any more; Ctrl+Del stays;
    // Shift+F8 beside F8 (the owner, 0.6.0~dev.4: the function keys' Shift layer)
    _mainWindow->actions()->setDefaultShortcuts(actAlternativeDelete,
        {QKeySequence(Qt::CTRL + Qt::Key_Delete), QKeySequence(Qt::SHIFT + Qt::Key_Delete), QKeySequence(Qt::SHIFT + Qt::Key_F8)});

    // navigation
    actRoot = action(PANERO_TEXT(i18n("File System Root (/)"), i18n("Top of the Drive")), "drive-harddisk-root", Qt::CTRL + Qt::Key_Backspace, _func, SLOT(root()), "root");
    actCdToOther = action(i18n("Go to Other Panel's Folder"), nullptr, Qt::CTRL + Qt::Key_Equal, _func, SLOT(cdToOtherPanel()), "cd to other panel");
    // Panero (D-024): the counterpart of Ctrl+=; "Sync Panels" (Alt+Shift+O) does the same
    // and is the key for it where Ctrl+Shift+= is Ctrl++, see markByPatternWins()
    actSendToOther = action(i18n("Show This Folder in the Other Panel"), nullptr, Qt::CTRL + Qt::SHIFT + Qt::Key_Equal, _func,
                            SLOT(syncOtherPanel()), "panero send folder to other panel");
    action(i18n("&Reload"), "view-refresh", Qt::CTRL + Qt::Key_R, _func, SLOT(reloadByUser()), "std_redisplay");
    actCancelRefresh = action(i18n("Cancel Refresh of View"), "dialog-cancel", 0, _gui, SLOT(cancelProgress()), "cancel refresh");
    // (Windows: shared folders, \\\\server\\share; D-077 W7)
    actFTPNewConnect = action(PANERO_TEXT(i18n("&Connect to Server…"), i18n("Open &Network Path…")), "network-connect", Qt::CTRL + Qt::Key_N, _func, SLOT(newFTPconnection()), "ftp new connection");
    actFTPDisconnect = action(i18n("&Disconnect"), "network-disconnect", Qt::SHIFT + Qt::CTRL + Qt::Key_D, _func, SLOT(FTPDisconnect()), "ftp disconnect");
#ifdef Q_OS_WIN
    _mainWindow->actions()->takeAction(actFTPDisconnect); // (a shared folder is left like any other)
#endif
    action(i18n("Sync Panels"), nullptr, Qt::ALT + Qt::SHIFT + Qt::Key_O, _func, SLOT(syncOtherPanel()), "sync panels");
    actJumpBack = action(i18n("Jump Back"), "go-jump", Qt::CTRL + Qt::Key_J, _gui, SLOT(jumpBack()), "jump_back");
    actSetJumpBack = action(i18n("Set Jump Back Point"), "go-jump-definition", Qt::CTRL + Qt::SHIFT + Qt::Key_J, _gui, SLOT(setJumpBack()), "set_jump_back");
    actSyncBrowse = action(i18n("Change Folders in Both &Panels"), "kr_syncbrowse_off", Qt::ALT + Qt::SHIFT + Qt::Key_Y, _gui, SLOT(toggleSyncBrowse()), "sync browse");
    actLocationBar = action(i18n("Go to Location Bar"), nullptr, Qt::CTRL + Qt::Key_L, _gui, SLOT(editLocation()), "location_bar");
    // Panero: no "Toggle Sidebar" (Alt+Down): the per-panel sidebar is removed
    // Panero: the bookmark keys open the Pinned list (D-022)
    action(i18n("Pinned Folders"), "bookmarks", Qt::CTRL + Qt::Key_D, _gui, SLOT(openBookmarks()), "bookmarks");
    action(i18n("Left Pinned Folders"), nullptr, 0, this, SLOT(openLeftBookmarks()), "left bookmarks");
    action(i18n("Right Pinned Folders"), nullptr, 0, this, SLOT(openRightBookmarks()), "right bookmarks");
    action(i18n("History"), nullptr, Qt::CTRL + Qt::Key_H, _gui, SLOT(openHistory()), "history");
    action(i18n("Left History"), nullptr, Qt::ALT + Qt::CTRL + Qt::Key_Left, this, SLOT(openLeftHistory()), "left history");
    action(i18n("Right History"), nullptr, Qt::ALT + Qt::CTRL + Qt::Key_Right, this, SLOT(openRightHistory()), "right history");
    // Panero (D-019): Ctrl+M is Multi-Rename; the drive lists open with Total
    // Commander's Alt+F1 / Alt+F2 (left / right) and Ctrl+Shift+Left/Right
    action(i18n("Media"), nullptr, QKeySequence(), _gui, SLOT(openMedia()), "media");
    action(i18n("Left Media"), nullptr, {QKeySequence(Qt::ALT + Qt::Key_F1), QKeySequence(Qt::CTRL + Qt::SHIFT + Qt::Key_Left)},
           this, SLOT(openLeftMedia()), "left media");
    action(i18n("Right Media"), nullptr, {QKeySequence(Qt::ALT + Qt::Key_F2), QKeySequence(Qt::CTRL + Qt::SHIFT + Qt::Key_Right)},
           this, SLOT(openRightMedia()), "right media");

    // quick search bar
    // Panero (FM-2): Find searches this folder and its subfolders
    action(i18n("Find…"), "system-search", Qt::CTRL + Qt::Key_F, _gui, SLOT(showSearchBar()), "search bar");
    action(i18n("Mark in This Folder…"), nullptr, Qt::CTRL + Qt::SHIFT + Qt::Key_S, _gui, SLOT(showSearchBarSelection()), "search bar selection");
    action(i18n("Filter This Folder…"), nullptr, Qt::CTRL + Qt::Key_I, _gui, SLOT(showSearchBarFilter()), "search bar filter");

    // and at last we can set the tool-tips
    actRoot->setToolTip(i18n("ROOT (/)"));

    actRenameF2->setToolTip(i18n("Rename file, folder, etc."));
    actViewFileF3->setToolTip(i18n("Open file in viewer."));
    actEditFileF4->setToolTip(i18n("<qt><p>Edit file.</p>"
                           "<p>The editor can be chosen in Settings; "
                           "the default is Panero's own <b>editor</b>.</p></qt>"));
    actCopyF5->setToolTip(i18n("Copy file from one panel to the other."));
    actMoveF6->setToolTip(i18n("Move file from one panel to the other."));
    actNewFolderF7->setToolTip(i18n("Create folder in current panel."));
    actDeleteF8->setToolTip(i18n("Delete file, folder, etc."));
    actTerminalF9->setToolTip(PANERO_TEXT(i18n("<qt><p>Open terminal in current folder.</p>"
                           "<p>The terminal can be chosen in Settings; "
                           "the default is <b>Konsole</b>.</p></qt>"),
                                          i18n("<qt><p>Open a terminal in the current folder.</p>"
                           "<p>The terminal can be defined in Settings, "
                           "default is <b>Windows Terminal</b> (or <b>PowerShell</b> when it is not installed).</p></qt>")));

}

void ListPanelActions::activePanelChanged()
{
    _gui.reconnect(activePanel()->gui);
    _func.reconnect(activePanel()->func);
}

void ListPanelActions::guiUpdated()
{
    QList<QAction*> actions;
    for (QAction *action : qAsConst(setViewActions))
        actions << action;
    static_cast<KrMainWindow*>(_mainWindow)->plugActionList("view_actionlist", actions);
}

inline KrPanel *ListPanelActions::activePanel()
{
    return static_cast<KrMainWindow*>(_mainWindow)->activePanel();
}

inline KrPanel *ListPanelActions::leftPanel()
{
    return static_cast<KrMainWindow*>(_mainWindow)->leftPanel();
}

inline KrPanel *ListPanelActions::rightPanel()
{
    return static_cast<KrMainWindow*>(_mainWindow)->rightPanel();
}

// set view type

void ListPanelActions::setView(int id)
{
    activePanel()->gui->changeType(id);
}

// navigation

void ListPanelActions::openLeftBookmarks()
{
    leftPanel()->gui->openBookmarks();
}

void ListPanelActions::openRightBookmarks()
{
    rightPanel()->gui->openBookmarks();
}

void ListPanelActions::openLeftHistory()
{
    leftPanel()->gui->openHistory();
}

void ListPanelActions::openRightHistory()
{
    rightPanel()->gui->openHistory();
}

void ListPanelActions::openLeftMedia()
{
    leftPanel()->gui->openMedia();
}

void ListPanelActions::openRightMedia()
{
    rightPanel()->gui->openMedia();
}

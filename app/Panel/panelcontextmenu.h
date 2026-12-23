/*
    SPDX-FileCopyrightText: 2003 Shie Erlich <erlich@users.sourceforge.net>
    SPDX-FileCopyrightText: 2003 Rafi Yanai <yanai@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANELCONTEXTMENU_H
#define PANELCONTEXTMENU_H

// QtWidgets
#include <QMenu>

#include <KService/KService>
#include <KIOWidgets/KFileItemActions>
#include <kio_version.h>

class KrPanel;


/**
 * The right-click context menu for files and folders in the panel view.
 *
 * An instance is created each time a menu is shown.
 */
class PanelContextMenu : public QMenu
{
    Q_OBJECT
public:
    /**
     * Show the menu. If @p background is true the menu is the folder/background
     * menu (no file targets) even when files are marked; otherwise it targets the
     * marked files, or the current file if nothing is marked.
     */
    static PanelContextMenu* run(const QPoint &pos, KrPanel *panel, bool background = false);

private:
    explicit PanelContextMenu(KrPanel *thePanel, bool background, QWidget *parent = nullptr);

    void buildMenu(bool background);
    void performAction(int id);
    /// Says so when files of the menu went away while it was open; false when all are there.
    bool saysWhatIsGone() const;
#ifdef Q_OS_WIN
    /// Panero (D-019): Explorer's menu with Panero's few items on top. False when
    /// Panero's own menu is to be shown instead (not a local folder, the user chose
    /// "Panero Menu", or no shell menu).
    static bool runShellMenu(const QPoint &pos, KrPanel *panel, bool background);
    /// Panero (D-020): "Always Keep on This Device" (a check box: unchecking clears
    /// the pin when all are pinned) or "Free Up Space" on @p paths.
    static void setCloudPin(KrPanel *panel, const QStringList &paths, bool freeUp);
#endif
    /// Panero: true for a menu text meaning "copy the path" (service menus)
    static bool isCopyPathText(const QString &text);
    /// Panero: hides service-menu entries duplicating Copy Path; false when
    /// none of @p added stays visible
    static bool hideCopyPathDuplicates(const QList<QAction *> &added);
    void addEmptyMenuEntries(); // adds the choices for a menu without selected items
#if KIO_VERSION < QT_VERSION_CHECK(5, 79, 0)
    void addCompressAndExtractPluginActions(); // adds various plugin actions
#endif

    enum ID {
        OPEN_ID,
        BROWSE_ID,
        OPEN_TERM_ID,
        OPEN_TAB_ID,
        CHOOSE_ID,
        MOUNT_ID,
        UNMOUNT_ID,
        TRASH_ID,
        EMPTY_TRASH_ID,
        RESTORE_TRASHED_FILE_ID,
        SYNC_SELECTED_ID,
        SEND_BY_EMAIL_ID,
        EJECT_ID,
        COPY_PATH_ID,        // Panero: copy the full path(s) to the clipboard
        TERMINAL_HERE_ID,    // Panero: terminal in this folder / the panel's folder
        CLOUD_KEEP_ID,       // Panero: keep a cloud folder on this device (R10)
        CLOUD_FREE_ID,       // Panero: free up space (remove the local copy)
        CLOUD_SYNC_ID,       // Panero: synchronise the local copy now
        CLOUD_AVAILABLE_ID,  // Panero: download files/folders into the drive's cache
        CLOUD_UNPIN_ID,      // Panero: stop keeping a synced copy of a folder
        CLOUD_GDOC_OPEN_ID,  // Panero: open a native Google document in the browser
        CLOUD_GDOC_SAVE_ID,  // Panero: save an Office copy of a Google document
        COMPRESS_ID,         // Panero: pack next to the files (D-024)
        EXTRACT_HERE_ID,     // Panero: unpack archives into their folder (D-024)
        EXTRACT_TO_ID,       // Panero: unpack archives to a folder that is asked for (FM-1)
        SHARE_LINK_ID,       // Panero: a cloud drive's share link to the clipboard (FM-9)
        FIND_DUPLICATES_ID,  // Panero: duplicates in the folders, or in the panel's folder (FM-3)
        WHAT_TAKES_SPACE_ID, // Panero: what takes space in the folder, or in the panel's folder (FM-6)
        SERVICE_LIST_ID // ALWAYS KEEP THIS ONE LAST!!!
    };

private:
    KrPanel *const panel;
    KFileItemList _items;
    KService::List offers;

};

#endif

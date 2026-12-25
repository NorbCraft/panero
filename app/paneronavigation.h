/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERONAVIGATION_H
#define PANERONAVIGATION_H

#include <QDockWidget>

#include <functional>

#ifndef Q_OS_WIN // cloud drives are Linux-only (rclone, FUSE)
#include "Cloud/panerocloud.h"
#endif
#include <QPointer>
#include <QSet>
#include <QUrl>

class QLabel;
class QListWidget;
class QProgressDialog;
class QListWidgetItem;
class QToolButton;
class KrFileTreeView;
class QMenu;
class QSplitter;
class KConfigGroup;

/**
 * Panero's single left sidebar: pinned favourite folders and a folder tree.
 *
 * It always acts on the *active* panel (left or right) - the title shows which
 * one - follows that panel's location, and opens pins/tree folders there.
 * The tree is KIO based (lazy, asynchronous), so network or removable locations
 * do not block the UI. Pins keep the full URL plus the identity of the drive
 * they live on, so an unmounted drive can be mounted through the normal system
 * authorisation, and an unavailable pin gives a recoverable error.
 *
 * Settings: "Panero Navigation" (visibility, tree mode) and "Panero Pins".
 */
class PaneroNavigationDock : public QDockWidget
{
    Q_OBJECT
public:
    explicit PaneroNavigationDock(QWidget *parent);
    /// The main window's sidebar (null before it exists).
    static PaneroNavigationDock *instance();
#ifndef Q_OS_WIN // no cloud drives on Windows yet
    /// Opens a cloud drive or server in the active panel, connecting it
    /// first when needed (progress window, offline fallback).
    void openCloudEntry(const PaneroCloud::Entry &entry);
    void showOfflineFiles(const QString &id);
    /// Add Cloud… (the sidebar's + menu; the first-start assistant after the window opens).
    void addCloud();
#endif

    /// The folders a new profile pins (Home and the desktop's own folders), with their
    /// labels; the first-start assistant offers them ("Panero Pins/Left Out Defaults").
    static QList<QPair<QUrl, QString>> defaultPins();

    /// Pin the active panel's current folder.
    void pinCurrentFolder();
    /// Pin a folder URL; returns false if it is invalid or already pinned.
    bool pinUrl(const QUrl &folderUrl, const QString &label = QString());
    void saveSettings() const;
    void restoreSettings();

    /**
     * The Pinned list as a menu (Bookmarks keys Ctrl+D, the panel's bookmarks
     * button, D-022): the pins, then "Pin Current Folder" and "Show in Sidebar".
     * @p open opens a pin's URL (default: the active panel).
     */
    void fillPinMenu(QMenu *menu, const std::function<void(const QUrl &)> &open = nullptr);

    /**
     * Imports Krusader's bookmarks (panero/krbookmarks.xml, folders flattened)
     * into the Pinned list once; the file is kept and a backup copy
     * krbookmarks.xml.before-pinned is written. Returns the number of new pins.
     * Exposed for tests.
     */
    static int importBookmarks(const QString &bookmarksFile, QList<QPair<QUrl, QString>> *pins);

public slots:
    /// The active panel changed or navigated.
    void activeLocationChanged(const QUrl &url, bool leftPanel);

protected:
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void openPin(QListWidgetItem *item);
    void pinContextMenu(const QPoint &pos);
    void treeUrlActivated(const QUrl &url);

private:
    /// Recent (FM-4): the 8 newest folders and files (PaneroRecent)
    void loadRecent();
    void recentContextMenu(const QPoint &pos);
    /// (the address, not the list's item: the list is filled again whenever it changes)
    void openRecent(const QUrl &url, bool folder);
    /// Home and the pins are not repeated in Recent.
    void updateRecentExcluded();
    void tracePins() const;
    /// The sections that can be hidden, from any section's title (right-click).
    void sectionsMenu(const QPoint &globalPos);
    QWidget *m_recentSection = nullptr;
    QListWidget *m_recent = nullptr;
    void updatePinHighlight();
    /// Highlights the cloud drive or server the active panel is in, else none.
    void updateCloudHighlight();
    void loadCloud();
    void cloudContextMenu(const QPoint &pos);
    QStringList m_cloudSignature; ///< Windows: the sync folders shown
    QWidget *m_cloudSection = nullptr;
    QListWidget *m_cloud = nullptr;
    /// Phones (D-045), shown only while one is connected
    void loadDevices();
    QWidget *m_devicesSection = nullptr;
    QListWidget *m_devices = nullptr;
    void leaveDrive(const QString &id, const QString &label, const QString &dir, bool byItself);
    QString m_pendingCloud;
    QPointer<QProgressDialog> m_connecting; ///< "Connecting to ..." while a drive mounts
    struct Pin {
        QUrl url;
        QString label;
        QString driveUdi;   ///< Solid UDI of the storage the folder lives on (local pins)
        QString driveLabel; ///< human readable drive name at pin time
    };

    void addPin(const Pin &pin);
    static QList<Pin> pinsIn(const KConfigGroup &group);
    /// What another Panero program pinned or unpinned since this one last read or wrote the list.
    void takeOtherPins();
    void savePins();
    void loadPins();
    void importBookmarksOnce();
    void openUrlInActivePanel(const QUrl &url);
    bool tryMountAndOpen(const Pin &pin);
    Pin pinFromItem(const QListWidgetItem *item) const;
    QMenu *createTreeOptionsMenu(QWidget *parent);
    KConfigGroup treeConfig() const;

    QListWidget *m_pins;
    QSet<QUrl> m_savedPins; ///< the list as this program last read or wrote it
    QToolButton *m_pinButton;
    KrFileTreeView *m_tree;
    QSplitter *m_splitter;
    QUrl m_currentUrl;
};

#endif // PANERONAVIGATION_H

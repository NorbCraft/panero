/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERODRIVEBAR_H
#define PANERODRIVEBAR_H

#include <QHash>
#include <QIcon>

#include <functional>
#include <QList>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QUrl>
#include <QWidget>

#include "../GUI/panerodrivefilter.h"

class ListPanel;
class QTimer;
class QToolButton;
class QSocketNotifier;
class QFile;

/// One drive button (D-019).
struct PaneroDrive {
    enum Kind { System, Home, Volume, Network, Cloud, NetworkPlaces, Phone };
    Kind kind = Volume;
    QString id;      ///< stable id for "hide this button"
    QString label;
    QString shortLabel; ///< "C:" on Windows; empty: the short button shows only the icon
    QIcon icon;
    QUrl url;        ///< where a click goes; invalid while not mounted
    QString udi;     ///< Solid device (volumes)
    QString cloudId; ///< PaneroCloud entry (clouds)
    QString protocol; ///< phones: "mtp" (Android) or "afc" (iPhone, photos)
    QString serial;   ///< phones: the device's serial number, part of gvfs' mount name
    QString activationUri; ///< phones through gvfs: "mtp://vivo_X300_…/" (D-046)
    QString usbDevice;     ///< phones through gvfs: "/dev/bus/usb/003/055"
    bool removable = false;
    bool optical = false;
    QString toolTip;
};

/**
 * The drives shown as buttons, shared by both panels. Built from the mount
 * table, Solid (udisks) and Panero's cloud entries only - no file access in
 * the GUI thread (D-018). Updates itself when something is mounted,
 * plugged in or removed.
 */
class PaneroDrives : public QObject
{
    Q_OBJECT
public:
    static PaneroDrives *instance();
    /// Before instance(): without cloud drives, which are the main window's (their list
    /// needs rclone and the keyring). For the file chooser in another process.
    static void leaveOutClouds();
    QList<PaneroDrive> drives() const
    {
        return m_drives;
    }
    /// Rebuild soon (several triggers in a row cause one rebuild).
    void scheduleRefresh();

    /**
     * Where a phone's files are (D-045, D-048): on gvfs desktops gvfs mounts it first, as
     * Files does (/run/user/<uid>/gvfs/mtp:host=…; the phone is then busy for other
     * programs); when that fails (KDE's MTP service holds it), KIO's mtp:/ worker. Without
     * gvfs, KIO's mtp:/ or afc:/ worker. @p done runs in the GUI thread with the location,
     * or an invalid URL after telling the user it did not open.
     */
    static void resolvePhone(const PaneroDrive &phone, QObject *context, const std::function<void(const QUrl &)> &done);

signals:
    void changed();

public:
    /**
     * Phones go through GNOME's gvfs (as Files does) on desktops that run it, and through
     * KIO's mtp/afc workers elsewhere. Mixing both makes the phone busy for the other
     * (KDE's MTP service and gvfs claim it), so Panero follows the desktop (D-046).
     */
    static bool gvfsPhones();

    /**
     * Phones KDE's MTP service (kmtpd in kiod5) holds, when it already runs: their own
     * names ("X300", not udev's "V2515") by USB device node and by Solid udi. Asks
     * asynchronously and never starts the service (D-047). @p done gets an empty hash
     * when it does not run.
     */
    static void kdeMtpPhones(QObject *context, const std::function<void(const QHash<QString, QString> &)> &done);

private:
    PaneroDrives();
    void refresh();
    /// Ask gvfs (`gio mount -li`) for phones; their names are the ones the phones give.
    void scanGvfsPhones();
    /// Ask KDE's MTP service for the names of the phones it holds.
    void scanKdePhones();
    /// KIO's mtp:/ (afc:/): the phone by its own name; @p failed when none is there.
    static void openPhoneWithKio(const PaneroDrive &phone, QObject *context, const std::function<void(const QUrl &)> &done,
                                 const std::function<void()> &failed);
    using GvfsPhone = PaneroDriveFilter::GioPhone;
    QList<GvfsPhone> m_gvfsPhones;
    QHash<QString, QString> m_kdePhoneNames; ///< kdeMtpPhones()
    QString m_kdePhoneSignature;
    QString m_phoneSignature; ///< Solid's phones the last scan saw (rescans on a change)
    bool m_scanning = false;
    int m_scanRetries = 0;
    QList<PaneroDrive> m_drives;
    QTimer *m_debounce = nullptr;
    QFile *m_mountInfo = nullptr;
    QSocketNotifier *m_mountNotifier = nullptr;
};

/**
 * A row of drive buttons above a panel (Total Commander style). A click opens
 * the drive in this panel; the drive the panel is on is highlighted.
 * Shown when "Show Drive Buttons" is on (Quick Settings, off by default).
 */
class PaneroDriveBar : public QWidget
{
    Q_OBJECT
public:
    explicit PaneroDriveBar(ListPanel *panel);
    static bool enabledInSettings();
    /// Settings > Drives & cloud (D-024): icon size 16 (small), 22 (medium,
    /// default) or 32 (large) ("Drive Button Icon Size")
    static int iconSizeInSettings();
    /// "icon" (icon only), "short" (short name), "beside" (name beside the
    /// icon, default) or "under" (name under the icon) ("Drive Button Text")
    static QString textInSettings();
    static QList<QPair<int, QString>> iconSizeOptions();
    static QList<QPair<QString, QString>> textOptions();
    static void saveAppearance(int iconSize, const QString &text);
    /// the short name of a drive: "C:" on Windows, otherwise the first word of
    /// its name (at most 10 characters)
    static QString shortName(const PaneroDrive &drive);

public slots:
    void setCurrentUrl(const QUrl &url);

private:
    void rebuild();
    void updateVisibility();
    void updateChecked();
    void open(const PaneroDrive &drive);
    void showMenu(PaneroDrive drive, QToolButton *button, const QPoint &pos);
    /// Windows: network drives, Network Locations and "Open Network Path..."
    void showNetworkMenu(QToolButton *button);
    ListPanel *m_panel;
    QUrl m_url;
    QList<QPointer<QToolButton>> m_buttons;
    QList<PaneroDrive> m_shown;
};

#endif // PANERODRIVEBAR_H

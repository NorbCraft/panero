/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerodrivebar.h"
#include "../Dialogs/paneromessage.h"
#include "../GUI/panerodriveactions.h"
#include "../GUI/panerovolumes.h"
#include "../ToolKit/panerolabel.h"

#include "listpanel.h"
#include "panelfunc.h"
#include "../GUI/panerodrivefilter.h"
#include "paneroappearance.h"
#include "../icon.h"
#include "../krglobal.h"
#include "../paneronavigation.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QDir>
#include <QFileInfo>
#include <QDBusConnectionInterface>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QProcess>
#include <QActionGroup>
#include <QFile>
#include <QFutureWatcher>
#include <QLayout>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QSet>
#include <QSocketNotifier>
#include <QStorageInfo>
#include <QStyle>
#include <QTimer>
#include <QDebug>
#include <QToolButton>
#include <QtConcurrent/QtConcurrentRun>

#include <memory>

#ifndef Q_OS_WIN
#include <unistd.h>
#endif

#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>
#include <KCoreAddons/KFormat>
#include <KWidgetsAddons/KMessageBox>
#include <KI18n/KLocalizedString>
#include <KIOCore/KMountPoint>
#include <KIO/ListJob>
#include <KIOCore/KProtocolInfo>
#include <Solid/Block>
#include <Solid/Device>
#include <Solid/DeviceNotifier>
#include <Solid/GenericInterface>
#include <Solid/OpticalDisc>
#include <Solid/OpticalDrive>
#include <Solid/PortableMediaPlayer>
#include <Solid/StorageAccess>
#include <Solid/StorageDrive>
#include <Solid/StorageVolume>

#ifndef Q_OS_WIN
#include "../Cloud/panerocloud.h"
#else
#include "../windows/phone/panerophonewpd.h"
#include "panerowinshell.h"
#include "panerowinshellmenu.h"
#include <QInputDialog>
#include <windows.h>
#endif

namespace
{
const char *const SETTINGS_GROUP = "Panero Drive Buttons";

QStringList hiddenIds()
{
    return KConfigGroup(krConfig, SETTINGS_GROUP).readEntry("Hidden", QStringList());
}

void setHiddenIds(const QStringList &ids)
{
    KConfigGroup g(krConfig, SETTINGS_GROUP);
    if (ids.isEmpty())
        g.deleteEntry("Hidden");
    else
        g.writeEntry("Hidden", ids);
    g.sync();
}

/// Wraps the buttons into more rows when the panel is narrow, so the bar
/// never forces the panel to be wider than the window allows.
class FlowLayout : public QLayout
{
public:
    explicit FlowLayout(QWidget *parent) : QLayout(parent)
    {
        setContentsMargins(2, 2, 2, 2);
    }
    ~FlowLayout() override
    {
        while (QLayoutItem *item = takeAt(0))
            delete item;
    }
    void addItem(QLayoutItem *item) override
    {
        m_items.append(item);
    }
    int count() const override
    {
        return m_items.size();
    }
    QLayoutItem *itemAt(int index) const override
    {
        return m_items.value(index);
    }
    QLayoutItem *takeAt(int index) override
    {
        return index >= 0 && index < m_items.size() ? m_items.takeAt(index) : nullptr;
    }
    Qt::Orientations expandingDirections() const override
    {
        return {};
    }
    bool hasHeightForWidth() const override
    {
        return true;
    }
    int heightForWidth(int width) const override
    {
        return doLayout(QRect(0, 0, width, 0), true);
    }
    void setGeometry(const QRect &rect) override
    {
        QLayout::setGeometry(rect);
        doLayout(rect, false);
    }
    QSize sizeHint() const override
    {
        return minimumSize();
    }
    QSize minimumSize() const override
    {
        QSize size;
        for (QLayoutItem *item : m_items)
            size = size.expandedTo(item->minimumSize());
        const QMargins m = contentsMargins();
        return size + QSize(m.left() + m.right(), m.top() + m.bottom());
    }

private:
    int doLayout(const QRect &rect, bool testOnly) const
    {
        const QMargins m = contentsMargins();
        const QRect area = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
        const int gap = 3;
        int x = area.x(), y = area.y(), lineHeight = 0;
        for (QLayoutItem *item : m_items) {
            if (item->isEmpty())
                continue;
            const QSize hint = item->sizeHint();
            if (x + hint.width() > area.right() + 1 && lineHeight > 0) {
                x = area.x();
                y += lineHeight + gap;
                lineHeight = 0;
            }
            if (!testOnly)
                item->setGeometry(QRect(QPoint(x, y), hint));
            x += hint.width() + gap;
            lineHeight = qMax(lineHeight, hint.height());
        }
        return y + lineHeight - rect.y() + m.bottom();
    }
    QList<QLayoutItem *> m_items;
};

bool isDataFsType(const QString &t)
{
    static const QStringList types{QStringLiteral("ntfs"),  QStringLiteral("ntfs3"), QStringLiteral("exfat"), QStringLiteral("ext4"),
                                   QStringLiteral("ext3"),  QStringLiteral("ext2"),  QStringLiteral("btrfs"), QStringLiteral("xfs"),
                                   QStringLiteral("f2fs"),  QStringLiteral("hfsplus"), QStringLiteral("vfat"), QStringLiteral("udf")};
    return types.contains(t);
}

/// @p icon with a small lock in its corner: a drive that asks for its password. (An emblem
/// of the icon theme is a dot at this size.)
QIcon withLock(const QIcon &icon)
{
    QIcon locked;
    for (const int size : {16, 22, 24, 32, 48, 64, 96}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        icon.paint(&p, 0, 0, size, size);
        const double w = qMax(8.0, size * 0.45), h = w * 0.72; // the lock's body
        const QRectF body(size - w, size - h, w, h);
        QPainterPath shackle;
        const QRectF bow(body.left() + w * 0.2, body.top() - w * 0.38, w * 0.6, w * 0.76);
        shackle.moveTo(bow.left(), body.top() + 1);
        shackle.arcTo(bow, 180, -180);
        shackle.lineTo(bow.right(), body.top() + 1);
        const double line = qMax(1.4, w * 0.16);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Qt::white, line + 2, Qt::SolidLine, Qt::RoundCap)); // stands out on any icon
        p.drawPath(shackle);
        p.drawRoundedRect(body, 1.5, 1.5);
        p.setPen(QPen(QColor(0x2b, 0x2f, 0x36), line));
        p.drawPath(shackle);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xf2, 0xb8, 0x24));
        p.drawRoundedRect(body, 1.5, 1.5);
        locked.addPixmap(pixmap);
    }
    return locked;
}

QString formatSize(qint64 bytes)
{
    return KFormat().formatByteSize(double(bytes));
}
}

// ---- PaneroDrives -----------------------------------------------------------

static bool s_withoutClouds = false;

void PaneroDrives::leaveOutClouds()
{
    s_withoutClouds = true;
}

PaneroDrives *PaneroDrives::instance()
{
    static PaneroDrives *self = new PaneroDrives;
    return self;
}

PaneroDrives::PaneroDrives()
{
    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(300);
    connect(m_debounce, &QTimer::timeout, this, &PaneroDrives::refresh);

    Solid::DeviceNotifier *notifier = Solid::DeviceNotifier::instance();
    connect(notifier, &Solid::DeviceNotifier::deviceAdded, this, &PaneroDrives::scheduleRefresh);
    connect(notifier, &Solid::DeviceNotifier::deviceRemoved, this, &PaneroDrives::scheduleRefresh);
#ifndef Q_OS_WIN
    // the kernel flags /proc/self/mountinfo when the mount table changes
    m_mountInfo = new QFile(QStringLiteral("/proc/self/mountinfo"), this);
    if (m_mountInfo->open(QIODevice::ReadOnly)) {
        m_mountInfo->readAll();
        m_mountNotifier = new QSocketNotifier(int(m_mountInfo->handle()), QSocketNotifier::Exception, this);
        connect(m_mountNotifier, &QSocketNotifier::activated, this, [this]() {
            m_mountInfo->seek(0);
            m_mountInfo->readAll();
            scheduleRefresh();
        });
    }
    if (!s_withoutClouds) {
        auto *cloud = PaneroCloud::instance();
        connect(cloud, &PaneroCloud::entriesChanged, this, &PaneroDrives::scheduleRefresh);
        connect(cloud, &PaneroCloud::mounted, this, &PaneroDrives::scheduleRefresh);
        connect(cloud, &PaneroCloud::unmounted, this, &PaneroDrives::scheduleRefresh);
    }
#else
    // drive letters come and go (USB sticks, network drives): look again now and then
    auto *poll = new QTimer(this);
    poll->setInterval(5000);
    connect(poll, &QTimer::timeout, this, &PaneroDrives::scheduleRefresh);
    poll->start();
#endif
    refresh();
}

void PaneroDrives::scheduleRefresh()
{
    m_debounce->start();
}

void PaneroDrives::refresh()
{
    QList<PaneroDrive> drives;
#ifdef Q_OS_WIN
    // QStorageInfo asks every volume (a disconnected network drive can take
    // seconds): in the background, then publish
    auto *watcher = new QFutureWatcher<QList<PaneroDrive>>(this);
    connect(watcher, &QFutureWatcher<QList<PaneroDrive>>::finished, this, [this, watcher]() {
        watcher->deleteLater();
        QList<PaneroDrive> found = watcher->result();
        // icons only in the GUI thread (QIcon/QPixmap are not thread-safe),
        // the ones Explorer shows for each drive
        for (PaneroDrive &d : found)
            d.icon = d.kind == PaneroDrive::Phone ? Icon(QStringLiteral("phone")) : PaneroWinShell::driveIcon(d.url.toLocalFile());
        // Total Commander's network button
        PaneroDrive net;
        net.kind = PaneroDrive::NetworkPlaces;
        net.id = QStringLiteral("network");
        net.label = i18nc("drive button", "Network");
        net.shortLabel = QStringLiteral("\\\\");
        net.icon = Icon(QStringLiteral("network-workgroup"));
        net.toolTip = i18n("Network drives, network locations and network paths");
        found << net;
        bool same = found.size() == m_drives.size();
        for (int i = 0; same && i < found.size(); ++i)
            same = found[i].id == m_drives[i].id && found[i].label == m_drives[i].label;
        m_drives = found;
        if (!same)
            emit changed();
    });
    watcher->setFuture(QtConcurrent::run([]() {
        QList<PaneroDrive> result;
        for (const QStorageInfo &v : QStorageInfo::mountedVolumes()) {
            const QString root = QDir::toNativeSeparators(v.rootPath()); // "C:\"
            if (root.size() < 2 || root.at(1) != QLatin1Char(':'))
                continue;
            PaneroDrive d;
            const bool remote = GetDriveTypeW(reinterpret_cast<const wchar_t *>(root.left(3).utf16())) == DRIVE_REMOTE;
            d.kind = remote ? PaneroDrive::Network : PaneroDrive::Volume;
            d.id = QStringLiteral("drive:") + root.left(2).toUpper();
            d.shortLabel = root.left(2).toUpper();
            d.label = v.name().isEmpty() ? root.left(2).toUpper() : QStringLiteral("%1 %2").arg(root.left(2).toUpper(), v.name());
            d.url = QUrl::fromLocalFile(v.rootPath());
            d.toolTip = root;
            if (v.isReady() && v.bytesTotal() > 0)
                d.toolTip += QLatin1Char('\n') + i18n("%1 free of %2", formatSize(v.bytesAvailable()), formatSize(v.bytesTotal()));
            result << d;
        }
        // Phones and cameras, as Explorer shows them under This PC (D-077 W6)
        for (const auto &phone : PaneroPhoneWpd::phones()) {
            PaneroDrive d;
            d.kind = PaneroDrive::Phone;
            d.id = QStringLiteral("phone:") + phone.id;
            d.label = phone.name;
            d.protocol = QStringLiteral("mtp");
            d.removable = true;
            d.toolTip = i18n("%1\nPhone: unlock it and choose \"File transfer\" on the phone", phone.name);
            result << d;
        }
        return result;
    }));
    return;
#else
    const QString home = QDir::homePath();
    PaneroDrive system;
    system.kind = PaneroDrive::System;
    system.id = QStringLiteral("system");
    system.label = i18nc("drive button for /", "System");
    system.icon = Icon(QStringLiteral("drive-harddisk"));
    system.url = QUrl::fromLocalFile(QStringLiteral("/"));
    system.toolTip = i18n("The whole system (/)");
    drives << system;
    PaneroDrive homeDrive;
    homeDrive.kind = PaneroDrive::Home;
    homeDrive.id = QStringLiteral("home");
    homeDrive.label = i18nc("drive button for the home folder", "Home");
    homeDrive.icon = Icon(QStringLiteral("go-home"));
    homeDrive.url = QUrl::fromLocalFile(home);
    homeDrive.toolTip = home;
    drives << homeDrive;

    // the mount table: which mount points are user-facing
    struct MountInfo {
        QString fsType, device;
        PaneroDriveFilter::Kind kind;
    };
    QHash<QString, MountInfo> mounts;
    for (const KMountPoint::Ptr &mp : KMountPoint::currentMountPoints()) {
        const QString point = mp->mountPoint();
        const auto kind = PaneroDriveFilter::classify(point, mp->mountType(), mp->mountedFrom(), home,
                                                      PaneroSlowPaths::isCloudRoot(point));
        mounts.insert(point, {mp->mountType(), mp->mountedFrom(), kind});
    }

    // disks, partitions and removable media (udisks): also unmounted ones
    QSet<QString> covered;
    QList<PaneroDrive> volumes;
    for (const Solid::Device &dev : Solid::Device::listFromType(Solid::DeviceInterface::StorageAccess)) {
        const auto *access = dev.as<Solid::StorageAccess>();
        const auto *vol = dev.as<Solid::StorageVolume>();
        const bool encrypted = vol && vol->usage() == Solid::StorageVolume::Encrypted;
        if (!access || !vol || vol->isIgnored() || !(encrypted || vol->usage() == Solid::StorageVolume::FileSystem))
            continue;
        const QString fs = vol->fsType();
        if (PaneroDriveFilter::isSystemFsType(fs))
            continue;
        // what is in an opened drive with a password: the drive itself is listed
        const auto *all = dev.as<Solid::GenericInterface>();
        if (all && all->property(QStringLiteral("CryptoBackingDevice")).value<QDBusObjectPath>().path().size() > 1)
            continue;
        const auto *block = dev.as<Solid::Block>();
        const QString devicePath = block ? block->device() : QString();
        if (devicePath.startsWith(QLatin1String("/dev/loop")))
            continue;
        const Solid::Device driveDev = dev.parent();
        const auto *storageDrive = driveDev.as<Solid::StorageDrive>();
        const bool removable = storageDrive && (storageDrive->isRemovable() || storageDrive->isHotpluggable());
        const bool optical = dev.is<Solid::OpticalDisc>();
        PaneroDrive d;
        d.kind = PaneroDrive::Volume;
        d.udi = dev.udi();
        d.id = QStringLiteral("volume:") + (vol->uuid().isEmpty() ? dev.udi() : vol->uuid());
        d.removable = removable || optical;
        d.optical = optical;
        d.label = !vol->label().isEmpty() ? vol->label() : dev.description();
        const bool locked = encrypted && !access->isAccessible();
        d.icon = Icon(dev.icon().isEmpty() ? QStringLiteral("drive-harddisk") : dev.icon());
        if (locked)
            d.icon = withLock(d.icon);
        if (access->isAccessible()) {
            const QString point = access->filePath();
            const auto known = mounts.constFind(point);
            const auto kind = known != mounts.constEnd() ? known->kind
                                                         : PaneroDriveFilter::classify(point, fs, devicePath, home, false);
            covered.insert(point);
            if (kind != PaneroDriveFilter::Kind::Local)
                continue; // "/", the home partition, /boot ...
            d.url = QUrl::fromLocalFile(point);
            d.toolTip = QStringLiteral("%1\n%2").arg(d.label, point);
        } else {
            // not mounted: removable media always; internal partitions only
            // when they look like data (EFI and recovery partitions do not)
            if (!d.removable && !(isDataFsType(fs) && vol->size() >= qint64(2) * 1024 * 1024 * 1024))
                continue;
            d.toolTip = locked ? i18n("%1 (protected, a click asks for its password)", d.label)
                               : i18n("%1 (not mounted, a click mounts it)", d.label);
        }
        if (vol->size() > 0)
            d.toolTip += QLatin1Char('\n') + formatSize(vol->size());
        volumes << d;
    }
    std::sort(volumes.begin(), volumes.end(), [](const PaneroDrive &a, const PaneroDrive &b) {
        if (a.removable != b.removable)
            return !a.removable; // internal first, then removable
        return a.label.localeAwareCompare(b.label) < 0;
    });
    drives << volumes;

    // Phones (D-045, D-046): Android over MTP and iPhones' photos over AFC. udev (Solid)
    // tells that one is connected; on gvfs desktops gvfs gives its name and mounts it.
    QStringList phoneUdis;
    QList<PaneroDrive> solidPhones;
    // mockups (dev/scripts/make-mockups.sh) show no phone of the machine they are shot on
    const QList<Solid::Device> players = qEnvironmentVariableIsSet("PANERO_MOCKUP")
        ? QList<Solid::Device>() : Solid::Device::listFromType(Solid::DeviceInterface::PortableMediaPlayer);
    for (const Solid::Device &dev : players) {
        const auto *player = dev.as<Solid::PortableMediaPlayer>();
        if (!player)
            continue;
        const QStringList protocols = player->supportedProtocols();
        const QString protocol = protocols.contains(QLatin1String("mtp")) ? QStringLiteral("mtp")
                                 : protocols.contains(QLatin1String("afc")) ? QStringLiteral("afc") : QString();
        if (protocol.isEmpty())
            continue;
        phoneUdis << dev.udi();
        PaneroDrive d;
        d.kind = PaneroDrive::Phone;
        d.udi = dev.udi();
        d.protocol = protocol;
        d.serial = player->driverHandle(protocol).toString();
        d.id = QStringLiteral("phone:") + (d.serial.isEmpty() ? dev.udi() : d.serial);
        d.label = !dev.product().isEmpty() ? dev.product() : dev.description();
        // the name the phone gives itself when KDE's MTP service has it (D-047)
        d.label = m_kdePhoneNames.value(dev.udi(), d.label);
        solidPhones << d;
    }
    phoneUdis.sort();
    const QString phoneSignature = phoneUdis.join(QLatin1Char('|'));
    if (gvfsPhones() && phoneSignature != m_phoneSignature && !m_scanning) {
        m_phoneSignature = phoneSignature;
        m_scanRetries = 0;
        scanGvfsPhones();
    }
    if (phoneSignature != m_kdePhoneSignature) {
        m_kdePhoneSignature = phoneSignature;
        scanKdePhones();
    }
    auto phoneDrive = [](PaneroDrive d) {
        d.removable = true;
        d.icon = Icon(d.protocol == QLatin1String("afc") ? QStringLiteral("phone-apple-iphone") : QStringLiteral("smartphone"),
                      Icon(QStringLiteral("phone")));
        d.toolTip = d.protocol == QLatin1String("afc")
            ? i18n("%1\niPhone or iPad: photos and videos (unlock it and choose Trust)", d.label)
            : i18n("%1\nPhone: unlock it and choose \"File transfer\" on the phone", d.label);
        return d;
    };
    if (gvfsPhones()) {
        KConfigGroup known(KSharedConfig::openConfig(), "Panero Phones");
        for (const GvfsPhone &g : qAsConst(m_gvfsPhones)) {
            PaneroDrive d;
            d.kind = PaneroDrive::Phone;
            d.protocol = QUrl(g.uri).scheme();
            d.activationUri = g.uri;
            d.usbDevice = g.device;
            d.id = QStringLiteral("phone:") + g.uri;
            // D-047/D-048: gvfs names a phone by udev's model code ("V2515"); the phone's
            // own name ("X300") comes from KDE's MTP service when that has seen it, or from
            // the last time it did. Opening goes through gvfs first (resolvePhone()).
            const QString host = QUrl(g.uri).host();
            const QString own = m_kdePhoneNames.value(g.device);
            if (!own.isEmpty() && !host.isEmpty() && known.readEntry(host, QString()) != own)
                known.writeEntry(host, own);
            d.label = !own.isEmpty() ? own : known.readEntry(host, g.name);
            drives << phoneDrive(d);
        }
    } else {
        for (const PaneroDrive &d : qAsConst(solidPhones))
            drives << phoneDrive(d);
    }

    // other local mounts (no udisks device, e.g. from fstab) and network shares
    QList<PaneroDrive> network;
    for (auto it = mounts.constBegin(); it != mounts.constEnd(); ++it) {
        if (covered.contains(it.key()))
            continue;
        if (it->kind == PaneroDriveFilter::Kind::Local || it->kind == PaneroDriveFilter::Kind::Network) {
            PaneroDrive d;
            const bool net = it->kind == PaneroDriveFilter::Kind::Network;
            d.kind = net ? PaneroDrive::Network : PaneroDrive::Volume;
            d.id = QStringLiteral("mount:") + it.key();
            d.label = net ? PaneroDriveFilter::networkLabel(it.key(), it->fsType, it->device)
                          : it.key().section(QLatin1Char('/'), -1, -1, QString::SectionSkipEmpty);
            d.icon = Icon(net ? QStringLiteral("folder-network") : QStringLiteral("drive-harddisk"));
            d.url = QUrl::fromLocalFile(it.key());
            d.toolTip = QStringLiteral("%1\n%2").arg(it->device, it.key());
            network << d;
        }
    }
    std::sort(network.begin(), network.end(), [](const PaneroDrive &a, const PaneroDrive &b) {
        return a.label.localeAwareCompare(b.label) < 0;
    });
    drives << network;

    // Panero's cloud drives and servers, in the sidebar's order
    PaneroCloud *cloud = s_withoutClouds ? nullptr : PaneroCloud::instance();
    const QList<PaneroCloud::Entry> clouds = cloud ? cloud->entries() : QList<PaneroCloud::Entry>();
    for (const PaneroCloud::Entry &e : clouds) {
        PaneroDrive d;
        d.kind = PaneroDrive::Cloud;
        d.id = QStringLiteral("cloud:") + e.id;
        d.cloudId = e.id;
        d.label = e.label;
        const bool ownIcon = e.rcloneType == QLatin1String("drive") || e.rcloneType == QLatin1String("onedrive");
        d.icon = e.isServer() ? Icon(QStringLiteral("network-server"))
                              : ownIcon ? PaneroCloud::iconForType(e.rcloneType) : Icon(QStringLiteral("folder-cloud"));
        if (e.isServer())
            d.url = e.url;
        else if (cloud->isMounted(e.id))
            d.url = QUrl::fromLocalFile(cloud->mountPath(e.id));
        d.toolTip = e.isServer() ? e.url.toDisplayString() : i18n("Cloud drive %1", e.label);
        drives << d;
    }

    // Total Commander's network button: the network neighbourhood (Windows
    // shares, NAS) through KIO's smb worker (kio-extras) when it is there
    if (KProtocolInfo::isKnownProtocol(QStringLiteral("smb"))) {
        PaneroDrive net;
        net.kind = PaneroDrive::NetworkPlaces;
        net.id = QStringLiteral("network");
        net.label = i18nc("drive button", "Network");
        net.icon = Icon(QStringLiteral("network-workgroup"));
        net.url = QUrl(QStringLiteral("smb:/"));
        net.toolTip = i18n("Computers and shares in the local network (smb:/)");
        drives << net;
    }
#endif

    bool same = drives.size() == m_drives.size();
    for (int i = 0; same && i < drives.size(); ++i)
        same = drives[i].id == m_drives[i].id && drives[i].label == m_drives[i].label && drives[i].url == m_drives[i].url;
    m_drives = drives;
    if (!same)
        emit changed();
}

bool PaneroDrives::gvfsPhones()
{
#ifdef Q_OS_WIN
    return false;
#else
    static const bool gvfs = []() {
        // Plasma has KDE's own MTP service; everywhere else gvfs handles phones when it is there
        if (qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QLatin1String("KDE"), Qt::CaseInsensitive))
            return false;
        if (QStandardPaths::findExecutable(QStringLiteral("gio")).isEmpty())
            return false;
        QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
        if (!bus)
            return false;
        const QString monitor = QStringLiteral("org.gtk.vfs.MTPVolumeMonitor");
        return bus->isServiceRegistered(monitor).value() || bus->activatableServiceNames().value().contains(monitor);
    }();
    return gvfs;
#endif
}

void PaneroDrives::scanKdePhones()
{
    kdeMtpPhones(this, [this](const QHash<QString, QString> &names) {
        if (names == m_kdePhoneNames)
            return;
        m_kdePhoneNames = names;
        scheduleRefresh();
    });
}

void PaneroDrives::kdeMtpPhones(QObject *context, const std::function<void(const QHash<QString, QString> &)> &done)
{
#ifdef Q_OS_WIN
    Q_UNUSED(context)
    done({});
#else
    const QString service = QStringLiteral("org.kde.kiod5");
    auto call = [service](const QString &path, const QString &interface, const QString &method, const QVariantList &args) {
        QDBusMessage m = QDBusMessage::createMethodCall(service, path, interface, method);
        m.setArguments(args);
        m.setAutoStartService(false); // never start kiod5 for this
        return QDBusConnection::sessionBus().asyncCall(m, 3000);
    };
    auto nodes = [](const QDBusPendingCall &call) {
        QStringList names;
        const QDBusPendingReply<QString> reply = call;
        if (reply.isError())
            return names;
        static const QRegularExpression node(QStringLiteral("<node name=\"([^\"]+)\""));
        auto it = node.globalMatch(reply.value());
        while (it.hasNext())
            names << it.next().captured(1);
        return names;
    };
    const QString introspectable = QStringLiteral("org.freedesktop.DBus.Introspectable");
    // only /modules itself: a call below /modules/kmtpd would load the module
    auto *modules = new QDBusPendingCallWatcher(call(QStringLiteral("/modules"), introspectable, QStringLiteral("Introspect"), {}), context);
    QObject::connect(modules, &QDBusPendingCallWatcher::finished, context, [=]() {
        modules->deleteLater();
        if (!nodes(*modules).contains(QLatin1String("kmtpd"))) {
            done({});
            return;
        }
        auto *devices = new QDBusPendingCallWatcher(call(QStringLiteral("/modules/kmtpd"), introspectable, QStringLiteral("Introspect"), {}), context);
        QObject::connect(devices, &QDBusPendingCallWatcher::finished, context, [=]() {
            devices->deleteLater();
            QStringList list = nodes(*devices).filter(QRegularExpression(QStringLiteral("^device\\d+$")));
            auto names = std::make_shared<QHash<QString, QString>>();
            auto left = std::make_shared<int>(list.size());
            if (list.isEmpty()) {
                done({});
                return;
            }
            for (const QString &dev : qAsConst(list)) {
                auto *props = new QDBusPendingCallWatcher(call(QStringLiteral("/modules/kmtpd/") + dev, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                               QStringLiteral("GetAll"), {QStringLiteral("org.kde.kmtp.Device")}),
                                                          context);
                QObject::connect(props, &QDBusPendingCallWatcher::finished, context, [=]() {
                    props->deleteLater();
                    const QDBusPendingReply<QVariantMap> reply = *props;
                    if (!reply.isError()) {
                        const QString name = reply.value().value(QStringLiteral("friendlyName")).toString();
                        const QString udi = reply.value().value(QStringLiteral("udi")).toString();
                        if (!name.isEmpty() && !udi.isEmpty()) {
                            names->insert(udi, name);
                            // "/org/kde/solid/udev/sys/devices/…/3-4" → /dev/bus/usb/003/055 (as gvfs names it)
                            const QString sys = udi.mid(udi.indexOf(QLatin1String("/sys/")));
                            QFile bus(sys + QLatin1String("/busnum")), num(sys + QLatin1String("/devnum"));
                            if (udi.contains(QLatin1String("/sys/")) && bus.open(QIODevice::ReadOnly) && num.open(QIODevice::ReadOnly)) {
                                const int b = bus.readAll().trimmed().toInt(), n = num.readAll().trimmed().toInt();
                                if (b > 0 && n > 0)
                                    names->insert(QStringLiteral("/dev/bus/usb/%1/%2").arg(b, 3, 10, QLatin1Char('0')).arg(n, 3, 10, QLatin1Char('0')), name);
                            }
                        }
                    }
                    if (--*left == 0)
                        done(*names);
                });
            }
        });
    });
#endif
}

void PaneroDrives::scanGvfsPhones()
{
#ifndef Q_OS_WIN
    m_scanning = true;
    auto *gio = new QProcess(this);
    connect(gio, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, gio]() {
        gio->deleteLater();
        m_scanning = false;
        // "Volume(0): X300" … "activation_root=mtp://vivo_X300_10AD…/"
        QList<GvfsPhone> found = PaneroDriveFilter::parseGioPhones(QString::fromUtf8(gio->readAllStandardOutput()));
        bool same = found.size() == m_gvfsPhones.size();
        for (int i = 0; same && i < found.size(); ++i)
            same = found[i].uri == m_gvfsPhones[i].uri && found[i].name == m_gvfsPhones[i].name
                && found[i].device == m_gvfsPhones[i].device;
        m_gvfsPhones = found;
        // gvfs needs a moment after udev to name a new phone: look again a few times
        if (found.isEmpty() && !m_phoneSignature.isEmpty() && m_scanRetries < 4) {
            ++m_scanRetries;
            QTimer::singleShot(1500, this, [this]() {
                if (!m_scanning)
                    scanGvfsPhones();
            });
        }
        if (!same)
            scheduleRefresh();
    });
    gio->start(QStringLiteral("gio"), {QStringLiteral("mount"), QStringLiteral("-li")});
#endif
}

void PaneroDrives::resolvePhone(const PaneroDrive &phone, QObject *context, const std::function<void(const QUrl &)> &done)
{
#ifdef Q_OS_WIN
    Q_UNUSED(context)
    QUrl url; // (what is wrong when it is locked, the panel's listing says)
    url.setScheme(QStringLiteral("mtp"));
    url.setPath(QLatin1Char('/') + phone.label + QLatin1Char('/'));
    done(url);
#else
    const bool iphone = phone.protocol == QLatin1String("afc");
    const QString name = phone.label;
    auto failed = [done, name, iphone]() {
        PaneroMessage::information(nullptr,
            iphone ? i18n("%1 did not open. Unlock it and tap Trust on the iPhone or iPad, then try again.", name)
                   : i18n("%1 did not open. Unlock the phone and choose \"File transfer\" in its USB notification, "
                          "then try again.", name),
            i18n("Phone"));
        done(QUrl());
    };
    if (phone.activationUri.isEmpty()) {
        openPhoneWithKio(phone, context, done, failed);
        return;
    }
    // D-048: the system's way first (gvfs, as Files opens it), KIO's mtp:/ when that fails
    // (KDE's MTP service may hold the phone; only one program can open it at a time)
    // the folder name keeps the host's case: "mtp:host=vivo_V2515_…" (QUrl would lower it)
    const QString base = QStringLiteral("/run/user/%1/gvfs/").arg(getuid());
    const QString folderName = PaneroDriveFilter::gvfsFolderName(phone.activationUri);
    auto *gio = new QProcess(context);
    const PaneroDrive copy = phone;
    QObject::connect(gio, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), context, [gio, base, folderName, done, failed, copy, iphone]() {
        gio->deleteLater();
        // "already mounted" is fine too; whether the folder is there decides
        auto *watcher = new QFutureWatcher<QString>(gio->parent());
        QObject::connect(watcher, &QFutureWatcher<QString>::finished, watcher, [watcher, done, failed, copy, iphone]() {
            watcher->deleteLater();
            const QString folder = watcher->result();
            if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                fprintf(stderr, "ui: phone gvfs folder=%s\n", folder.isEmpty() ? "none" : qPrintable(folder));
            if (!folder.isEmpty()) {
                done(QUrl::fromLocalFile(folder));
                return;
            }
            if (iphone) {
                failed();
                return;
            }
            openPhoneWithKio(copy, watcher->parent(), done, failed);
        });
        watcher->setFuture(QtConcurrent::run([base, folderName]() {
            const QString found = PaneroDriveFilter::findGvfsFolder(folderName, QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot));
            return found.isEmpty() ? QString() : base + found;
        }));
    });
    gio->start(QStringLiteral("gio"), {QStringLiteral("mount"), phone.activationUri});
#endif
}

void PaneroDrives::openPhoneWithKio(const PaneroDrive &phone, QObject *context, const std::function<void(const QUrl &)> &done,
                                    const std::function<void()> &failed)
{
#ifdef Q_OS_WIN
    Q_UNUSED(phone)
    Q_UNUSED(context)
    Q_UNUSED(failed)
    done(QUrl());
#else
    // KIO's mtp worker names phones as they call themselves ("X300"), not by udev's
    // model code ("V2515"): look under mtp:/ for the name
    const QString protocol = phone.protocol.isEmpty() ? QStringLiteral("mtp") : phone.protocol;
    const QString label = phone.label;
    const QString known = instance()->m_kdePhoneNames.value(phone.usbDevice.isEmpty() ? phone.udi : phone.usbDevice);
    auto *job = KIO::listDir(QUrl(protocol + QStringLiteral(":/")), KIO::HideProgressInfo);
    auto names = std::make_shared<QStringList>();
    QObject::connect(job, &KIO::ListJob::entries, context, [names](KIO::Job *, const KIO::UDSEntryList &entries) {
        for (const KIO::UDSEntry &e : entries) {
            const QString name = e.stringValue(KIO::UDSEntry::UDS_NAME);
            if (!name.isEmpty() && name != QLatin1String("."))
                names->append(name);
        }
    });
    QObject::connect(job, &KJob::result, context, [names, protocol, label, known, done, failed](KJob *job) {
        QString name;
        if (names->size() == 1)
            name = names->first();
        for (const QString &n : qAsConst(*names)) {
            if (n.compare(label, Qt::CaseInsensitive) == 0 || n == known)
                name = n;
        }
        if (job->error() || names->isEmpty()) {
            failed();
            return;
        }
        PaneroDrives::instance()->scanKdePhones(); // its own name for the button
        // several phones and no match: the list of phones
        done(QUrl(protocol + QStringLiteral(":/") + (name.isEmpty() ? QString() : name + QLatin1Char('/'))));
    });
#endif
}

// ---- PaneroDriveBar ----------------------------------------------------------

PaneroDriveBar::PaneroDriveBar(ListPanel *panel) : QWidget(panel), m_panel(panel)
{
    setObjectName(QStringLiteral("paneroDriveBar"));
    new FlowLayout(this);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    connect(PaneroAppearance::instance(), &PaneroAppearance::settingsChanged, this, &PaneroDriveBar::updateVisibility);
    updateVisibility();
}

bool PaneroDriveBar::enabledInSettings()
{
    return KConfigGroup(krConfig, "Panero Appearance").readEntry("Show Drive Buttons", true); // D-046
}

int PaneroDriveBar::iconSizeInSettings()
{
    const int size = KConfigGroup(krConfig, "Panero Appearance").readEntry("Drive Button Icon Size", 22);
    return size <= 16 ? 16 : size >= 32 ? 32 : 22;
}

QString PaneroDriveBar::textInSettings()
{
    const QString text = KConfigGroup(krConfig, "Panero Appearance").readEntry("Drive Button Text", QString());
    if (text == QLatin1String("icon") || text == QLatin1String("short") || text == QLatin1String("under"))
        return text;
    return QStringLiteral("beside");
}

QList<QPair<int, QString>> PaneroDriveBar::iconSizeOptions()
{
    return {{16, i18nc("drive button icon size", "Small (16 px)")},
            {22, i18nc("drive button icon size", "Medium (22 px)")},
            {32, i18nc("drive button icon size", "Large (32 px)")}};
}

QList<QPair<QString, QString>> PaneroDriveBar::textOptions()
{
#ifdef Q_OS_WIN
    const QString shortLabel = i18nc("drive button text", "Short name (C:)");
#else
    const QString shortLabel = i18nc("drive button text", "Short name");
#endif
    return {{QStringLiteral("icon"), i18nc("drive button text", "Icon only")},
            {QStringLiteral("short"), shortLabel},
            {QStringLiteral("beside"), i18nc("drive button text", "Name beside the icon")},
            {QStringLiteral("under"), i18nc("drive button text", "Name under the icon")}};
}

void PaneroDriveBar::saveAppearance(int iconSize, const QString &text)
{
    KConfigGroup look(krConfig, "Panero Appearance");
    look.writeEntry("Drive Button Icon Size", iconSize);
    look.writeEntry("Drive Button Text", text);
}

QString PaneroDriveBar::shortName(const PaneroDrive &drive)
{
    if (!drive.shortLabel.isEmpty())
        return drive.shortLabel;
    QString word = drive.label.section(QLatin1Char(' '), 0, 0, QString::SectionSkipEmpty);
    if (word.isEmpty())
        word = drive.label;
    if (word.length() > 10)
        word = word.left(9) + QChar(0x2026);
    return word;
}

void PaneroDriveBar::updateVisibility()
{
    const bool on = enabledInSettings();
    if (on) {
        // the drive list is created on first use: with the bar off nobody
        // pays for the udisks queries
        connect(PaneroDrives::instance(), &PaneroDrives::changed, this, &PaneroDriveBar::rebuild, Qt::UniqueConnection);
        rebuild();
    }
    setVisible(on);
}

void PaneroDriveBar::rebuild()
{
    for (const QPointer<QToolButton> &b : qAsConst(m_buttons))
        delete b.data();
    m_buttons.clear();
    m_shown.clear();
    const QStringList hidden = hiddenIds();
    const int iconSize = iconSizeInSettings();
    const QString text = textInSettings();
    for (const PaneroDrive &d : PaneroDrives::instance()->drives()) {
        if (hidden.contains(d.id))
            continue;
        auto *b = new QToolButton(this);
        b->setAutoRaise(true);
        b->setCheckable(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setIconSize(QSize(iconSize, iconSize));
        b->setIcon(d.icon);
        // the full name is always in the tooltip
        const QString toolTip = d.toolTip.startsWith(d.label) ? d.toolTip : d.label + QLatin1Char('\n') + d.toolTip;
        if (text == QLatin1String("icon")) {
            b->setToolButtonStyle(Qt::ToolButtonIconOnly);
            b->setText(paneroLabel(d.label));
            b->setToolTip(toolTip);
        } else if (text == QLatin1String("short")) {
            b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            b->setText(paneroLabel(shortName(d)));
            b->setToolTip(toolTip);
        } else {
            b->setToolButtonStyle(text == QLatin1String("under") ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonTextBesideIcon);
            b->setText(paneroLabel(d.label));
            b->setToolTip(d.toolTip);
        }
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        const int index = m_shown.size();
        connect(b, &QToolButton::clicked, this, [this, index]() {
            if (index < m_shown.size())
                open(m_shown.at(index));
            updateChecked();
        });
        connect(b, &QToolButton::customContextMenuRequested, this, [this, index, b](const QPoint &pos) {
            if (index < m_shown.size())
                showMenu(m_shown.at(index), b, pos);
        });
        layout()->addWidget(b);
        m_buttons << b;
        m_shown << d;
    }
    updateChecked();
    updateGeometry();
    // (for the window tests, dev/scripts/gui-look-test.sh)
    qDebug() << "Panero drive buttons:" << m_buttons.size() << "icon size" << iconSize << "text" << text
             << "height" << (m_buttons.isEmpty() ? 0 : m_buttons.first()->sizeHint().height());
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        QTimer::singleShot(0, this, [this]() { // once they have their places
            QString places;
            for (const QPointer<QToolButton> &b : qAsConst(m_buttons)) {
                const QPoint at = b ? b->mapToGlobal(b->rect().center()) : QPoint();
                if (b && b->isVisible())
                    places += QStringLiteral(" %1=%2,%3").arg(b->text().replace(QLatin1String("&&"), QLatin1String("&")).replace(QLatin1Char(' '), QLatin1Char('_'))).arg(at.x()).arg(at.y());
            }
            fprintf(stderr, "ui: drive buttons%s\n", qPrintable(places));
        });
    }
}

void PaneroDriveBar::setCurrentUrl(const QUrl &url)
{
    m_url = url;
    updateChecked();
}

void PaneroDriveBar::updateChecked()
{
    // the drive with the longest matching location (Home beats System)
    int best = -1, bestLength = -1;
    const QString path = m_url.isLocalFile() ? QDir::cleanPath(m_url.toLocalFile()) : QString();
    for (int i = 0; i < m_shown.size(); ++i) {
        const QUrl &u = m_shown.at(i).url;
        if (!u.isValid())
            continue;
        int length = -1;
        if (u.isLocalFile() && !path.isEmpty()) {
            const QString base = QDir::cleanPath(u.toLocalFile());
            if (path == base || path.startsWith(base == QLatin1String("/") ? base : base + QLatin1Char('/')))
                length = base.length();
        } else if (!u.isLocalFile() && !m_url.isLocalFile() && u.scheme() == m_url.scheme() && u.host() == m_url.host()) {
            length = u.path().length();
        }
        if (length > bestLength) {
            best = i;
            bestLength = length;
        }
    }
    for (int i = 0; i < m_buttons.size(); ++i) {
        if (m_buttons.at(i))
            m_buttons.at(i)->setChecked(i == best);
    }
}

void PaneroDriveBar::open(const PaneroDrive &drive)
{
    m_panel->slotFocusOnMe();
#ifndef Q_OS_WIN
    if (drive.kind == PaneroDrive::Cloud) {
        // as a click in the sidebar: connects first when needed, in the active panel
        if (PaneroNavigationDock *dock = PaneroNavigationDock::instance()) {
            dock->openCloudEntry(PaneroCloud::instance()->entry(drive.cloudId));
            return;
        }
    }
#endif
#ifdef Q_OS_WIN
    if (drive.kind == PaneroDrive::NetworkPlaces) {
        for (int i = 0; i < m_shown.size(); ++i) {
            if (m_shown.at(i).kind == PaneroDrive::NetworkPlaces && m_buttons.value(i))
                showNetworkMenu(m_buttons.at(i));
        }
        return;
    }
#endif
    if (drive.kind == PaneroDrive::Phone) {
        QPointer<ListPanel> panel = m_panel;
        PaneroDrives::resolvePhone(drive, this, [panel](const QUrl &url) {
            if (panel && url.isValid())
                panel->func->openUrl(url);
        });
        return;
    }
    if (drive.url.isValid()) {
        m_panel->func->openUrl(drive.url);
        return;
    }
    if (!drive.udi.isEmpty()) {
        QPointer<ListPanel> panel = m_panel;
        PaneroVolumes::mount(drive.udi, this, [panel](const QString &folder) {
            if (panel)
                panel->func->openUrl(QUrl::fromLocalFile(folder));
        });
    }
}

void PaneroDriveBar::showMenu(PaneroDrive drive, QToolButton *button, const QPoint &pos)
{
    QMenu menu(this);
    QAction *openOther = nullptr, *unmount = nullptr, *eject = nullptr, *hide = nullptr, *showAll = nullptr;
    if (drive.url.isValid() && drive.kind != PaneroDrive::Cloud)
        openOther = menu.addAction(Icon(QStringLiteral("view-split-left-right")), i18n("Open in Other Panel"));
#ifdef Q_OS_WIN
    if (!drive.udi.isEmpty() && drive.url.isValid() && drive.removable) {
        if (drive.optical)
            eject = menu.addAction(Icon(QStringLiteral("media-eject")), i18n("Eject"));
        else
            unmount = menu.addAction(Icon(QStringLiteral("media-eject")), i18n("Safely Remove"));
    }
#else
    if (drive.kind == PaneroDrive::Cloud) {
        menu.addAction(Icon(QStringLiteral("document-properties")), i18n("Properties"), &menu, [this, drive]() {
            const auto *cloud = PaneroCloud::instance();
            const auto entry = cloud->entry(drive.cloudId);
            const QString state = entry.isServer() ? i18n("Configured server")
                : cloud->isMounted(entry.id) ? i18n("Connected")
                : cloud->isMounting(entry.id) ? i18n("Connecting") : i18n("Disconnected");
            PaneroMessage::information(this, i18n("<p><b>%1</b></p><p>%2</p>", drive.label.toHtmlEscaped(), state.toHtmlEscaped()),
                                     i18n("Properties"));
        });
    }
    // Properties, Mount/Unmount, Safely Remove, Eject, Format or Edit in Disks (D-022)
    if (drive.kind == PaneroDrive::System || drive.kind == PaneroDrive::Home || drive.kind == PaneroDrive::Volume
        || drive.kind == PaneroDrive::Network) {
        if (openOther)
            menu.addSeparator();
        PaneroDriveActions::addTo(&menu, drive.udi, drive.url.isLocalFile() ? drive.url.toLocalFile() : QString(), this);
    }
#endif
    if (!menu.isEmpty())
        menu.addSeparator();
#ifndef Q_OS_WIN
    auto *sizeMenu = menu.addMenu(i18n("Icon Size"));
    auto *sizes = new QActionGroup(sizeMenu);
    const int iconSize = iconSizeInSettings();
    for (const auto &option : iconSizeOptions()) {
        QAction *action = sizeMenu->addAction(option.second);
        action->setData(option.first);
        action->setCheckable(true);
        action->setChecked(option.first == iconSize);
        sizes->addAction(action);
    }
    auto *textMenu = menu.addMenu(i18n("Text Position")); // Panero: as on the toolbar (D-046)
    auto *texts = new QActionGroup(textMenu);
    const QString text = textInSettings();
    for (const auto &option : textOptions()) {
        QAction *action = textMenu->addAction(option.second);
        action->setData(option.first);
        action->setCheckable(true);
        action->setChecked(option.first == text);
        texts->addAction(action);
    }
    menu.addSeparator();
#endif
    hide = menu.addAction(Icon(QStringLiteral("view-hidden")), i18n("Hide This Button"));
    const int hiddenCount = hiddenIds().size();
    if (hiddenCount > 0)
        showAll = menu.addAction(Icon(QStringLiteral("view-visible")), i18np("Show the Hidden Button", "Show the %1 Hidden Buttons", hiddenCount));
    QAction *chosen = nullptr;
#ifdef Q_OS_WIN
    // Explorer's drive menu (Open, Properties, Format, Eject, BitLocker, ...) with these on top
    QAction openHere(this);
    const bool shellMenu = drive.url.isLocalFile() && drive.kind != PaneroDrive::NetworkPlaces
        && PaneroWinShell::execItemMenu(this, drive.url.toLocalFile(), &menu, button->mapToGlobal(pos), &chosen, &openHere);
    if (shellMenu && chosen == &openHere) {
        open(drive);
        updateChecked();
        return;
    }
    if (!shellMenu)
#endif
        chosen = menu.exec(button->mapToGlobal(pos));
    if (!chosen)
        return;
#ifndef Q_OS_WIN
    if (chosen->actionGroup() == sizes || chosen->actionGroup() == texts) {
        saveAppearance(chosen->actionGroup() == sizes ? chosen->data().toInt() : iconSizeInSettings(),
                       chosen->actionGroup() == texts ? chosen->data().toString() : textInSettings());
        krConfig->sync();
        emit PaneroDrives::instance()->changed();
        return;
    }
#endif
    if (chosen == openOther) {
        m_panel->otherPanel()->func->openUrl(drive.url);
    } else if (chosen == hide) {
        QStringList ids = hiddenIds();
        ids << drive.id;
        setHiddenIds(ids);
        emit PaneroDrives::instance()->changed(); // both panels rebuild
    } else if (chosen == showAll) {
        setHiddenIds({});
        emit PaneroDrives::instance()->changed();
    } else if (chosen == unmount || chosen == eject) {
        if (chosen == eject)
            PaneroVolumes::eject(drive.udi, this);
        else
            PaneroVolumes::unmount(drive.udi, this);
    }
}

void PaneroDriveBar::showNetworkMenu(QToolButton *button)
{
#ifdef Q_OS_WIN
    QMenu menu(this);
    // network drives (letters) first
    for (const PaneroDrive &d : PaneroDrives::instance()->drives()) {
        if (d.kind != PaneroDrive::Network)
            continue;
        const QUrl url = d.url;
        menu.addAction(d.icon, d.label, this, [this, url]() { m_panel->func->openUrl(url); });
    }
    // Explorer's Network Locations: folders with a target.lnk shortcut
    const QString shortcuts = QDir::fromNativeSeparators(qEnvironmentVariable("APPDATA")) + QLatin1String("/Microsoft/Windows/Network Shortcuts");
    const QFileInfoList places = QDir(shortcuts).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    bool first = true;
    for (const QFileInfo &place : places) {
        const QFileInfo link(place.absoluteFilePath() + QLatin1String("/target.lnk"));
        const QString target = link.symLinkTarget();
        if (target.isEmpty())
            continue;
        if (first && !menu.isEmpty())
            menu.addSeparator();
        first = false;
        menu.addAction(Icon(QStringLiteral("folder-network")), place.fileName(), this, [this, target]() {
            m_panel->func->openUrl(QUrl::fromLocalFile(target));
        });
    }
    if (!menu.isEmpty())
        menu.addSeparator();
    menu.addAction(Icon(QStringLiteral("network-connect")), i18n("Open Network Path…"), this, [this]() {
        bool ok = false;
        const QString path = QInputDialog::getText(this, i18n("Open Network Path"), i18n("Network path, for example \\\\server\\share:"),
                                                   QLineEdit::Normal, QStringLiteral("\\\\"), &ok).trimmed();
        if (ok && path.size() > 2)
            m_panel->func->openUrl(QUrl::fromLocalFile(QDir::fromNativeSeparators(path)));
    });
    menu.exec(button->mapToGlobal(QPoint(0, button->height())));
#else
    Q_UNUSED(button)
#endif
}

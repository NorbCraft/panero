/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerodrivebar.h"
#include "../GUI/panerodriveactions.h"

#include "listpanel.h"
#include "panelfunc.h"
#include "../GUI/panerodrivefilter.h"
#include "paneroappearance.h"
#include "../icon.h"
#include "../krglobal.h"
#include "../paneronavigation.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QDir>
#include <QActionGroup>
#include <QFile>
#include <QFutureWatcher>
#include <QLayout>
#include <QMenu>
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
#include <KIOCore/KProtocolInfo>
#include <Solid/Block>
#include <Solid/Device>
#include <Solid/DeviceNotifier>
#include <Solid/OpticalDisc>
#include <Solid/OpticalDrive>
#include <Solid/PortableMediaPlayer>
#include <Solid/StorageAccess>
#include <Solid/StorageDrive>
#include <Solid/StorageVolume>

#ifndef Q_OS_WIN
#include "../Cloud/panerocloud.h"
#else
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

QString formatSize(qint64 bytes)
{
    return KFormat().formatByteSize(double(bytes));
}
}

// ---- PaneroDrives -----------------------------------------------------------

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
    auto *cloud = PaneroCloud::instance();
    connect(cloud, &PaneroCloud::entriesChanged, this, &PaneroDrives::scheduleRefresh);
    connect(cloud, &PaneroCloud::mounted, this, &PaneroDrives::scheduleRefresh);
    connect(cloud, &PaneroCloud::unmounted, this, &PaneroDrives::scheduleRefresh);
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
            d.icon = PaneroWinShell::driveIcon(d.url.toLocalFile());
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
        if (!access || !vol || vol->isIgnored() || vol->usage() != Solid::StorageVolume::FileSystem)
            continue;
        const QString fs = vol->fsType();
        if (PaneroDriveFilter::isSystemFsType(fs))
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
        d.icon = Icon(dev.icon().isEmpty() ? QStringLiteral("drive-harddisk") : dev.icon());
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
            d.toolTip = i18n("%1 (not mounted, a click mounts it)", d.label);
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

    // Phones (D-045): Android over MTP and iPhones' photos over AFC, as udev reports them
    // (libmtp's rules, usbmuxd); where the files are is decided when one is opened
    for (const Solid::Device &dev : Solid::Device::listFromType(Solid::DeviceInterface::PortableMediaPlayer)) {
        const auto *player = dev.as<Solid::PortableMediaPlayer>();
        if (!player)
            continue;
        const QStringList protocols = player->supportedProtocols();
        const QString protocol = protocols.contains(QLatin1String("mtp")) ? QStringLiteral("mtp")
                                 : protocols.contains(QLatin1String("afc")) ? QStringLiteral("afc") : QString();
        if (protocol.isEmpty())
            continue;
        PaneroDrive d;
        d.kind = PaneroDrive::Phone;
        d.udi = dev.udi();
        d.protocol = protocol;
        d.serial = player->driverHandle(protocol).toString();
        d.id = QStringLiteral("phone:") + (d.serial.isEmpty() ? dev.udi() : d.serial);
        d.label = !dev.product().isEmpty() ? dev.product() : dev.description();
        d.icon = Icon(protocol == QLatin1String("afc") ? QStringLiteral("phone-apple-iphone") : QStringLiteral("smartphone"),
                      Icon(QStringLiteral("phone")));
        d.removable = true;
        d.toolTip = protocol == QLatin1String("afc")
            ? i18n("%1\niPhone or iPad: photos and videos (unlock it and choose Trust)", d.label)
            : i18n("%1\nPhone: unlock it and choose \"File transfer\" on the phone", d.label);
        drives << d;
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
    auto *cloud = PaneroCloud::instance();
    for (const PaneroCloud::Entry &e : cloud->entries()) {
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

void PaneroDrives::resolvePhone(const PaneroDrive &phone, QObject *context, const std::function<void(const QUrl &)> &done)
{
#ifdef Q_OS_WIN
    Q_UNUSED(phone)
    Q_UNUSED(context)
    done(QUrl()); // phones are not detected on Windows (Explorer shows them)
#else
    auto *watcher = new QFutureWatcher<QUrl>(context);
    QObject::connect(watcher, &QFutureWatcher<QUrl>::finished, context, [watcher, done]() {
        watcher->deleteLater();
        done(watcher->result());
    });
    const QString protocol = phone.protocol;
    const QString serial = phone.serial;
    const QString label = phone.label;
    watcher->setFuture(QtConcurrent::run([protocol, serial, label]() {
        // gvfs names its mounts "mtp:host=<vendor>_<model>_<serial>" or "afc:host=<udid>"; its
        // FUSE root lists them from gvfsd-fuse's memory (a user action, in a worker thread)
        const QDir gvfs(QStringLiteral("/run/user/%1/gvfs").arg(getuid()));
        const QStringList mounts = gvfs.entryList({protocol + QStringLiteral(":host=*")}, QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &name : mounts) {
            if (mounts.size() == 1 || (!serial.isEmpty() && name.contains(serial)))
                return QUrl::fromLocalFile(gvfs.absoluteFilePath(name));
        }
        // KIO's workers (kio-extras): mtp:/<device> and afc:/
        if (protocol == QLatin1String("mtp"))
            return QUrl(QStringLiteral("mtp:/") + label + QLatin1Char('/'));
        return QUrl(QStringLiteral("afc:/"));
    }));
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
    return KConfigGroup(krConfig, "Panero Appearance").readEntry("Show Drive Buttons", false);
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
            b->setText(d.label);
            b->setToolTip(toolTip);
        } else if (text == QLatin1String("short")) {
            b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            b->setText(shortName(d));
            b->setToolTip(toolTip);
        } else {
            b->setToolButtonStyle(text == QLatin1String("under") ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonTextBesideIcon);
            b->setText(d.label);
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
        Solid::Device dev(drive.udi);
        auto *access = dev.as<Solid::StorageAccess>();
        if (!access)
            return;
        QPointer<ListPanel> panel = m_panel;
        auto connection = std::make_shared<QMetaObject::Connection>();
        *connection = connect(access, &Solid::StorageAccess::setupDone, this,
                              [panel, connection, udi = drive.udi](Solid::ErrorType error, const QVariant &, const QString &doneUdi) {
                                  if (doneUdi != udi)
                                      return;
                                  QObject::disconnect(*connection); // once
                                  if (error != Solid::NoError || !panel)
                                      return;
                                  auto *a = Solid::Device(udi).as<Solid::StorageAccess>();
                                  if (a && a->isAccessible())
                                      panel->func->openUrl(QUrl::fromLocalFile(a->filePath()));
                              });
        access->setup();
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
            KMessageBox::information(this, i18n("<p><b>%1</b></p><p>%2</p>", drive.label.toHtmlEscaped(), state.toHtmlEscaped()),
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
    auto *textMenu = menu.addMenu(i18n("Text"));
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
        Solid::Device dev(drive.udi);
        if (chosen == eject) {
            if (auto *opticalDrive = dev.parent().as<Solid::OpticalDrive>()) {
                opticalDrive->eject();
                return;
            }
        }
        if (auto *access = dev.as<Solid::StorageAccess>())
            access->teardown();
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

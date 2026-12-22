/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroprogramplaces.h"

#include "Cloud/panerocloud.h"
#include "Cloud/panerocloudservice.h"
#include "FileSystem/panerospecialfolders.h"
#include "Panel/panerodrivebar.h"
#include "ToolKit/paneropinnedfolders.h"
#include "defaults.h"
#include "krglobal.h"
#include "paneronavigation.h"
#include "panerorecent.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <Solid/Device>
#include <Solid/StorageAccess>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QProcess>
#include <QTimer>

#include <memory>

namespace
{
const char CloudPrefix[] = "cloud:";
const char DevicePrefix[] = "device:";
const char FolderPrefix[] = "folder:"; ///< PaneroPlacesSource::folderId()
/// Longer than the slowest provider's own limit (60 s) and Panero's start.
constexpr int LimitMs = 100000;

QIcon folderIcon(const QString &path)
{
    const QString special = PaneroSpecialFolders::iconName(path);
    return QIcon::fromTheme(special.isEmpty() ? QStringLiteral("inode-directory") : special);
}

bool holds(const PaneroCloudService::Drive &drive, const QString &path)
{
    return path == drive.path || path.startsWith(drive.path + QLatin1Char('/'));
}

void trace(const QString &text)
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: places %s", qPrintable(text));
}
}

PaneroProgramPlaces::PaneroProgramPlaces()
    : QObject(qApp)
{
}

void PaneroProgramPlaces::install(bool mainWindow)
{
    static PaneroProgramPlaces *places = nullptr;
    if (places)
        return;
    if (!mainWindow)
        PaneroDrives::leaveOutClouds(); // rclone and the keyring are the main window's
    places = new PaneroProgramPlaces;
    PaneroPlacesSource::setInstance(places);
}

// ================================================================ the lists

bool PaneroProgramPlaces::showsRecent() const
{
    return PaneroRecent::shown();
}

bool PaneroProgramPlaces::showsCloud() const
{
    return KConfigGroup(krConfig, "Panero Appearance").readEntry("Show Cloud", PANERO_CLOUD_DEFAULT);
}

QList<PaneroPlace> PaneroProgramPlaces::recent() const
{
    QList<PaneroPlace> places;
    for (const PaneroRecentList::Item &item : PaneroRecent::self()->items()) {
        PaneroPlace place;
        place.path = item.url.toLocalFile();
        if (place.path.isEmpty())
            continue;
        place.folder = item.folder;
        place.label = item.url.fileName().isEmpty() ? place.path : item.url.fileName();
        place.toolTip = place.path;
        place.icon = item.folder ? folderIcon(place.path)
                                 : QIcon::fromTheme(QMimeDatabase().mimeTypeForFile(place.path, QMimeDatabase::MatchExtension).iconName());
        places << place;
    }
    return places;
}

QList<PaneroPlace> PaneroProgramPlaces::cloud() const
{
    QList<PaneroPlace> places;
    for (const PaneroCloudService::Drive &drive : PaneroCloudService::knownDrives()) {
        PaneroPlace place;
        place.id = QLatin1String(CloudPrefix) + drive.id;
        place.label = drive.label;
        // the sidebar's icons: Google Drive's and OneDrive's own, a cloud for the others
        const bool own = drive.type == QLatin1String("drive") || drive.type == QLatin1String("onedrive");
        place.icon = own ? PaneroCloud::iconForType(drive.type) : QIcon::fromTheme(QStringLiteral("folder-cloud"));
        if (drive.connected)
            place.path = drive.path;
        place.toolTip = drive.connected ? i18n("Cloud drive %1\nConnected", drive.label) : i18n("Cloud drive %1\nA click connects it", drive.label);
        places << place;
    }
    return places;
}

QList<PaneroPlace> PaneroProgramPlaces::devices() const
{
    QList<PaneroPlace> places;
    for (const PaneroDrive &drive : PaneroDrives::instance()->drives()) {
        const bool phone = drive.kind == PaneroDrive::Phone;
        if (drive.kind != PaneroDrive::System && drive.kind != PaneroDrive::Volume && !phone
            && !(drive.kind == PaneroDrive::Network && drive.url.isLocalFile()))
            continue; // (Home is pinned, clouds have their section)
        PaneroPlace place;
        place.id = QLatin1String(DevicePrefix) + drive.id;
        place.label = drive.label;
        place.icon = drive.icon;
        place.toolTip = drive.toolTip;
        if (!phone && drive.url.isLocalFile())
            place.path = QDir::cleanPath(drive.url.toLocalFile());
        places << place;
    }
    return places;
}

void PaneroProgramPlaces::onChanged(QObject *context, const std::function<void()> &changedNow)
{
    static bool connected = false;
    if (!connected) {
        connected = true;
        connect(PaneroRecent::self(), &PaneroRecent::changed, this, &PaneroProgramPlaces::changed);
        connect(PaneroDrives::instance(), &PaneroDrives::changed, this, &PaneroProgramPlaces::changed);
        if (!PaneroNavigationDock::instance()) {
            // without the main window nobody tells which folders are pinned
            QSet<QString> pinned{QUrl::fromLocalFile(QDir::homePath()).toString()};
            for (const auto &pin : PaneroPinnedFolders::pinned())
                pinned << pin.first.toString();
            PaneroRecent::self()->setExcluded(pinned);
        }
        PaneroRecent::self()->refresh();
    }
    connect(this, &PaneroProgramPlaces::changed, context, changedNow);
}

bool PaneroProgramPlaces::isReady(const QString &path) const
{
    for (const PaneroCloudService::Drive &drive : PaneroCloudService::knownDrives()) {
        if (holds(drive, path))
            return drive.connected;
    }
    return true;
}

// ================================================================ opening a place

void PaneroProgramPlaces::open(const QString &id, QObject *context, const std::function<void(const QString &, const QString &)> &done)
{
    cancel(id);
    Opening opening;
    opening.context = context;
    opening.done = done;
    opening.limit = new QTimer(this);
    opening.limit->setSingleShot(true);
    connect(opening.limit, &QTimer::timeout, this, [this, id]() {
        answer(id, QString(), i18n("Panero did not answer."));
    });
    if (id.startsWith(QLatin1String(CloudPrefix))) {
        opening.drive = id.mid(int(qstrlen(CloudPrefix)));
    } else if (id.startsWith(QLatin1String(FolderPrefix))) {
        opening.path = id.mid(int(qstrlen(FolderPrefix)));
        for (const PaneroCloudService::Drive &drive : PaneroCloudService::knownDrives()) {
            if (holds(drive, opening.path))
                opening.drive = drive.id;
        }
    }
    m_openings.insert(id, opening);
    opening.limit->start(LimitMs);
    if (!opening.drive.isEmpty())
        openCloud(id);
    else if (id.startsWith(QLatin1String(DevicePrefix)))
        openDevice(id, id.mid(int(qstrlen(DevicePrefix))));
    else
        answer(id, opening.path, QString());
}

void PaneroProgramPlaces::answer(const QString &id, const QString &path, const QString &error)
{
    if (!m_openings.contains(id))
        return; // cancelled, or answered already
    const Opening opening = m_openings.take(id);
    opening.limit->deleteLater();
    trace(QStringLiteral("opened %1 path=%2 error=%3").arg(id, path, error));
    emit changed();
    if (opening.context)
        opening.done(path, error);
}

void PaneroProgramPlaces::cancel(const QString &id)
{
    if (!m_openings.contains(id))
        return;
    const Opening opening = m_openings.take(id);
    opening.limit->deleteLater();
    if (opening.drive.isEmpty())
        return;
    QDBusMessage call = QDBusMessage::createMethodCall(PaneroCloudService::busName(), PaneroCloudService::objectPath(), PaneroCloudService::busName(),
                                                       QStringLiteral("cancelDrive"));
    call << opening.drive;
    call.setAutoStartService(false);
    QDBusConnection::sessionBus().asyncCall(call, 3000);
}

void PaneroProgramPlaces::openCloud(const QString &id)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface()) {
        answer(id, QString(), i18n("Cloud drives need the desktop's session bus."));
        return;
    }
    if (!m_listening) {
        m_listening = true;
        // (also within one process: the bus gives the answer back)
        bus.connect(PaneroCloudService::busName(), PaneroCloudService::objectPath(), PaneroCloudService::busName(), QStringLiteral("driveConnected"), this,
                    SLOT(driveConnected(QString, QString)));
        bus.connect(PaneroCloudService::busName(), PaneroCloudService::objectPath(), PaneroCloudService::busName(), QStringLiteral("driveFailed"), this,
                    SLOT(driveFailed(QString, QString)));
        auto *gone = new QDBusServiceWatcher(PaneroCloudService::busName(), bus, QDBusServiceWatcher::WatchForUnregistration, this);
        connect(gone, &QDBusServiceWatcher::serviceUnregistered, this, [this]() {
            for (const QString &open : m_openings.keys()) {
                if (!m_openings.value(open).drive.isEmpty())
                    answer(open, QString(), i18n("Panero was closed."));
            }
        });
    }
    if (bus.interface()->isServiceRegistered(PaneroCloudService::busName()) || !bus.interface()->isServiceRegistered(QStringLiteral(PANERO_APP_ID))) {
        askPanero(id, true);
        return;
    }
    // Panero's name without this service: a tool on its own (then the bus starts the main
    // window), or a main window of an older version, whose drives a second one must not touch
    const QDBusMessage look = QDBusMessage::createMethodCall(QStringLiteral(PANERO_APP_ID), QStringLiteral("/Instances"),
                                                             QStringLiteral("org.freedesktop.DBus.Introspectable"), QStringLiteral("Introspect"));
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(look, 3000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, id]() {
        watcher->deleteLater();
        const QDBusPendingReply<QString> reply = *watcher;
        const bool window = reply.isError() ? reply.error().type() == QDBusError::NoReply : reply.value().contains(QLatin1String("<node name="));
        if (window)
            answer(id, QString(), i18n("Close Panero and start it again: the version that is running cannot connect cloud drives for other programs yet."));
        else
            askPanero(id, true);
    });
}

void PaneroProgramPlaces::askPanero(const QString &id, bool mayStart)
{
    if (!m_openings.contains(id))
        return;
    QDBusMessage call = QDBusMessage::createMethodCall(PaneroCloudService::busName(), PaneroCloudService::objectPath(), PaneroCloudService::busName(),
                                                       QStringLiteral("connectDrive"));
    call << m_openings.value(id).drive;
    trace(QStringLiteral("asks Panero for %1").arg(m_openings.value(id).drive));
    // the bus starts Panero when it does not run (io.github.norbcraft.panero.Cloud.service)
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, LimitMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, id, mayStart]() {
        watcher->deleteLater();
        if (!watcher->isError())
            return; // the drive's own answer follows
        trace(QStringLiteral("Panero not asked: %1").arg(watcher->error().name()));
        if (mayStart && watcher->error().type() == QDBusError::ServiceUnknown)
            startPanero(id); // not installed as a service (an AppImage, a build folder)
        else
            answer(id, QString(), i18n("Panero could not be started to connect the cloud drive."));
    });
}

void PaneroProgramPlaces::startPanero(const QString &id)
{
    auto *there = new QDBusServiceWatcher(PaneroCloudService::busName(), QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForRegistration, this);
    connect(there, &QDBusServiceWatcher::serviceRegistered, this, [this, there, id]() {
        there->deleteLater();
        askPanero(id, false);
    });
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), {QStringLiteral("--background")})) {
        there->deleteLater();
        answer(id, QString(), i18n("Panero could not be started to connect the cloud drive."));
    }
}

void PaneroProgramPlaces::driveConnected(const QString &drive, const QString &path)
{
    for (const QString &id : m_openings.keys()) {
        const Opening opening = m_openings.value(id);
        if (opening.drive == drive)
            answer(id, opening.path.isEmpty() ? path : opening.path, QString());
    }
}

void PaneroProgramPlaces::driveFailed(const QString &drive, const QString &message)
{
    for (const QString &id : m_openings.keys()) {
        if (m_openings.value(id).drive == drive)
            answer(id, QString(), message);
    }
}

void PaneroProgramPlaces::openDevice(const QString &id, const QString &device)
{
    for (const PaneroDrive &drive : PaneroDrives::instance()->drives()) {
        if (drive.id != device)
            continue;
        if (drive.kind == PaneroDrive::Phone) {
            const QString name = drive.label;
            PaneroDrives::resolvePhone(drive, this, [this, id, name](const QUrl &url) {
                // KIO's own address (mtp:/) is no folder for other programs
                answer(id, url.isLocalFile() ? url.toLocalFile() : QString(),
                       url.isLocalFile() ? QString() : i18n("“%1” could not be opened as a folder. Unlock the phone and choose “File transfer” on it.", name));
            });
            return;
        }
        auto *access = Solid::Device(drive.udi).as<Solid::StorageAccess>();
        if (!access)
            break;
        const QString udi = drive.udi, name = drive.label;
        auto connection = std::make_shared<QMetaObject::Connection>();
        *connection = connect(access, &Solid::StorageAccess::setupDone, this,
                              [this, connection, id, udi, name](Solid::ErrorType error, const QVariant &, const QString &doneUdi) {
                                  if (doneUdi != udi)
                                      return;
                                  QObject::disconnect(*connection); // once
                                  const auto *mounted = Solid::Device(udi).as<Solid::StorageAccess>();
                                  const bool ok = error == Solid::NoError && mounted && mounted->isAccessible();
                                  answer(id, ok ? mounted->filePath() : QString(), ok ? QString() : i18n("“%1” could not be mounted.", name));
                              });
        access->setup();
        return;
    }
    answer(id, QString(), i18n("This device is not connected any more."));
}

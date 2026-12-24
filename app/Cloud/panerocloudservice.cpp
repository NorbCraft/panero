/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerocloudservice.h"
#include "panerocloud.h"
#include "panerocloudutils.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QTimer>
#include <QWidget>

namespace
{
const char Group[] = "Panero Cloud Drives"; ///< per drive: "label|type|folder"
constexpr int ListWaitMs = 10000;
}

QString PaneroCloudService::busName()
{
    return QStringLiteral(PANERO_APP_ID ".Cloud");
}

QString PaneroCloudService::objectPath()
{
    return QStringLiteral("/Cloud");
}

void PaneroCloudService::remember()
{
    if (!PaneroCloud::instance()->isListed())
        return;
    KConfigGroup known(KSharedConfig::openConfig(), Group);
    QStringList ids;
    for (const PaneroCloud::Entry &entry : PaneroCloud::instance()->entries()) {
        if (!entry.isRclone())
            continue;
        ids << entry.id;
        const QStringList facts{entry.label, entry.rcloneType, PaneroCloud::mountFolder(entry)};
        if (known.readEntry(entry.id, QStringList()) != facts)
            known.writeEntry(entry.id, facts);
    }
    for (const QString &id : known.keyList()) {
        if (id != QLatin1String("Order") && !ids.contains(id))
            known.deleteEntry(id);
    }
    if (known.readEntry("Order", QStringList()) != ids)
        known.writeEntry("Order", ids);
    known.sync(); // for the dialogs of other programs
}

QList<PaneroCloudService::Drive> PaneroCloudService::knownDrives()
{
    // the mount table only: a look at the folder itself would wait for the drive
    QStringList mounts;
    QFile table(QStringLiteral("/proc/self/mountinfo"));
    if (table.open(QIODevice::ReadOnly))
        mounts = PaneroCloudUtils::parseMountInfo(table.readAll());
    const QString base = PaneroCloudUtils::mountBaseDir();
    const QString real = QFileInfo(base).canonicalFilePath(); // the mount table's name for it
    QList<Drive> drives;
    const KConfigGroup known(KSharedConfig::openConfig(), Group);
    for (const QString &id : known.readEntry("Order", QStringList())) {
        const QStringList facts = known.readEntry(id, QStringList());
        if (facts.size() < 3)
            continue;
        Drive drive;
        drive.id = id;
        drive.label = facts.at(0);
        drive.type = facts.at(1);
        drive.path = (real.isEmpty() ? base : real) + QLatin1Char('/') + facts.at(2);
        drive.connected = mounts.contains(drive.path);
        drives << drive;
    }
    return drives;
}

PaneroCloudService::PaneroCloudService(QWidget *window)
    : QObject(window)
    , m_window(window)
{
    PaneroCloud *cloud = PaneroCloud::instance();
    connect(cloud, &PaneroCloud::mounted, this, [this](const QString &id, const QUrl &url) {
        emit driveConnected(id, url.toLocalFile());
    });
    connect(cloud, &PaneroCloud::mountFailed, this, &PaneroCloudService::driveFailed);
    connect(cloud, &PaneroCloud::entriesChanged, this, &PaneroCloudService::remember);
    remember();
    connect(cloud, &PaneroCloud::entriesChanged, this, [this, cloud]() {
        for (const QString &id : m_waiting.keys()) {
            if (cloud->entry(id).id.isEmpty())
                continue;
            m_waiting.take(id)->deleteLater();
            begin(id);
        }
    });
}

bool PaneroCloudService::start(QWidget *window)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    // the object first: a call that is waiting for the name finds it
    auto *service = new PaneroCloudService(window);
    if (bus.isConnected() && bus.registerObject(objectPath(), service, QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals)
        && bus.interface()) {
        // a second window waits for the name and has it when the first one closes
        bus.interface()->registerService(busName(), QDBusConnectionInterface::QueueService, QDBusConnectionInterface::DontAllowReplacement);
        return true;
    }
    bus.unregisterObject(objectPath());
    delete service;
    return false;
}

void PaneroCloudService::connectDrive(const QString &id)
{
    if (!PaneroCloud::instance()->entry(id).id.isEmpty()) {
        // after this call has been answered: what follows may show a question
        QTimer::singleShot(0, this, [this, id]() {
            begin(id);
        });
        return;
    }
    if (m_waiting.contains(id))
        return;
    // Panero was started just for this: the list of drives is being read
    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, this, [this, id]() {
        m_waiting.take(id)->deleteLater();
        emit driveFailed(id, i18n("Panero does not know this cloud drive any more."));
    });
    m_waiting.insert(id, timer);
    timer->start(ListWaitMs);
    PaneroCloud::instance()->refresh();
}

void PaneroCloudService::begin(const QString &id)
{
    PaneroCloud *cloud = PaneroCloud::instance();
    const PaneroCloud::Entry entry = cloud->entry(id);
    if (!entry.isRclone()) {
        emit driveFailed(id, i18n("Other programs can only use cloud drives, not servers."));
        return;
    }
    if (cloud->isMounted(id)) {
        emit driveConnected(id, cloud->mountPath(id));
        return;
    }
    // (what is missing is said and offered in Panero's window)
    if (!cloud->ensureRclone(m_window)) {
        emit driveFailed(id, i18n("“%1” could not be connected. Panero's window says why.", entry.label));
        return;
    }
    cloud->mount(entry);
}

void PaneroCloudService::cancelDrive(const QString &id)
{
    if (QTimer *timer = m_waiting.take(id))
        timer->deleteLater();
    if (PaneroCloud::instance()->isMounting(id))
        PaneroCloud::instance()->cancelMount(id);
}

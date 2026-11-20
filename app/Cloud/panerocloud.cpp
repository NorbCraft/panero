/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerocloud.h"
#include "panerocloudutils.h"
#ifdef Q_OS_LINUX
#include "panerosystemcloud.h"
#endif

#include <QCoreApplication>
#include <KConfigCore/KConfigGroup>
#include <KI18n/KLocalizedString>
#include <KWidgetsAddons/KMessageBox>

namespace
{
const char CLOUD_GROUP[] = "Panero Cloud";

QString serverId(const QUrl &url)
{
    return QLatin1String("server:") + url.toString();
}
}

PaneroCloud *PaneroCloud::instance()
{
    static auto *cloud = new PaneroCloud(QCoreApplication::instance());
    return cloud;
}

PaneroCloud::PaneroCloud(QObject *parent)
    : QObject(parent), m_config(KSharedConfig::openConfig())
#ifdef Q_OS_LINUX
    , m_systemCloud(new PaneroSystemCloud([this]() { emit entriesChanged(); }))
#endif
{
}

PaneroCloud::~PaneroCloud() = default;

void PaneroCloud::setConfig(KSharedConfigPtr config)
{
    m_config = config ? config : KSharedConfig::openConfig();
    emit entriesChanged();
}

QList<PaneroCloud::Entry> PaneroCloud::entries() const
{
    QList<Entry> result;
    for (const auto &server : PaneroCloudUtils::readServers(KConfigGroup(m_config, CLOUD_GROUP)))
        result.append({serverId(server.url), server.label, server.url});
#ifdef Q_OS_LINUX
    for (const auto &drive : m_systemCloud->mountedDrives())
        result.append({drive.url.toString(), drive.label, drive.url});
#endif
    return result;
}

PaneroCloud::Entry PaneroCloud::entry(const QString &id) const
{
    for (const Entry &entry : entries()) {
        if (entry.id == id)
            return entry;
    }
    return {};
}

PaneroCloud::Entry PaneroCloud::addServer(const QUrl &url, const QString &label)
{
    QUrl clean = url;
    clean.setPassword(QString());
    const QString name = label.trimmed().isEmpty() ? PaneroCloudUtils::defaultServerLabel(clean) : label.trimmed();

    KConfigGroup group(m_config, CLOUD_GROUP);
    auto servers = PaneroCloudUtils::readServers(group);
    for (auto &server : servers) {
        if (server.url == clean) {
            server.label = name;
            PaneroCloudUtils::writeServers(group, servers);
            emit entriesChanged();
            return {serverId(clean), name, clean};
        }
    }
    servers.append({clean, name});
    PaneroCloudUtils::writeServers(group, servers);
    emit entriesChanged();
    return {serverId(clean), name, clean};
}

bool PaneroCloud::removeEntry(const Entry &entry)
{
    if (!entry.isServer())
        return false;
    KConfigGroup group(m_config, CLOUD_GROUP);
    auto servers = PaneroCloudUtils::readServers(group);
    for (int i = 0; i < servers.size(); ++i) {
        if (servers.at(i).url == entry.url) {
            servers.removeAt(i);
            PaneroCloudUtils::writeServers(group, servers);
            emit entriesChanged();
            return true;
        }
    }
    return false;
}

void PaneroCloud::confirmAndRemove(QWidget *parent, const Entry &entry)
{
    if (!entry.isServer())
        return;
    const auto answer = KMessageBox::warningTwoActions(parent,
        i18n("Remove the saved connection to %1?", entry.label.toHtmlEscaped()), i18n("Remove Connection"),
        KGuiItem(i18n("Remove"), QStringLiteral("list-remove")), KStandardGuiItem::cancel());
    if (answer == KMessageBox::PrimaryAction)
        removeEntry(entry);
}

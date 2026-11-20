/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <gio/gio.h>

#include "panerosystemcloud.h"

#include <algorithm>
#include <utility>
#include <QCryptographicHash>

namespace
{
bool validName(const QString &name)
{
    return !name.isEmpty() && name != QLatin1String(".") && name != QLatin1String("..")
        && !name.contains(QLatin1Char('/')) && !name.contains(QChar::Null);
}
}

PaneroSystemCloud::PaneroSystemCloud(std::function<void()> changed)
    : m_monitor(g_volume_monitor_get()), m_changed(std::move(changed))
{
    if (m_changed) {
        g_signal_connect(m_monitor, "mount-added", G_CALLBACK(mountChanged), this);
        g_signal_connect(m_monitor, "mount-changed", G_CALLBACK(mountChanged), this);
        g_signal_connect(m_monitor, "mount-removed", G_CALLBACK(mountChanged), this);
    }
}

PaneroSystemCloud::~PaneroSystemCloud()
{
    g_signal_handlers_disconnect_by_data(m_monitor, this);
    g_object_unref(m_monitor);
}

void PaneroSystemCloud::mountChanged(GVolumeMonitor *, void *, void *self)
{
    static_cast<PaneroSystemCloud *>(self)->m_changed();
}

QUrl PaneroSystemCloud::driveUrl(const QByteArray &gioUri)
{
    const QUrl uri = QUrl::fromEncoded(gioUri, QUrl::StrictMode);
    if (!uri.isValid() || uri.host().isEmpty() || !uri.password().isEmpty() || uri.hasQuery() || uri.hasFragment()
        || (uri.scheme() != QLatin1String("google-drive") && uri.scheme() != QLatin1String("onedrive"))) {
        return {};
    }
    const QByteArray id = QCryptographicHash::hash(gioUri, QCryptographicHash::Sha256).toHex();
    return QUrl::fromEncoded("panerocloud:/" + id);
}

QUrl PaneroSystemCloud::childUrl(const QUrl &parent, const QString &name)
{
    if (!validName(name))
        return {};
    QUrl child = parent.adjusted(QUrl::StripTrailingSlash);
    child.setPath(child.path() + QLatin1Char('/') + name, QUrl::DecodedMode);
    return child;
}

bool PaneroSystemCloud::pathParts(const QUrl &url, QStringList &parts)
{
    if (!url.isValid() || url.scheme() != QLatin1String("panerocloud") || !url.authority().isEmpty()
        || url.hasQuery() || url.hasFragment() || !url.path().startsWith(QLatin1Char('/'))) {
        return false;
    }

    parts.clear();
    const auto encodedParts = url.path(QUrl::FullyEncoded).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString &encoded : encodedParts) {
        const QString name = QUrl::fromPercentEncoding(encoded.toLatin1());
        if (!validName(name))
            return false;
        parts.append(name);
    }
    return true;
}

QList<PaneroSystemCloud::Drive> PaneroSystemCloud::mountedDrives() const
{
    QList<Drive> drives;
    GList *mounts = g_volume_monitor_get_mounts(m_monitor);
    for (GList *node = mounts; node; node = node->next) {
        GMount *mount = G_MOUNT(node->data);
        GFile *root = g_mount_get_root(mount);
        gchar *uri = g_file_get_uri(root);
        const QUrl url = driveUrl(uri);
        if (url.isValid()) {
            gchar *name = g_mount_get_name(mount);
            drives.append({QString::fromUtf8(name), url, QByteArray(uri)});
            g_free(name);
        }
        g_free(uri);
        g_object_unref(root);
        g_object_unref(mount);
    }
    g_list_free(mounts);
    std::sort(drives.begin(), drives.end(), [](const Drive &a, const Drive &b) {
        return QString::localeAwareCompare(a.label, b.label) < 0;
    });
    return drives;
}

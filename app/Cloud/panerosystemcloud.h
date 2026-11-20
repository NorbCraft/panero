/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSYSTEMCLOUD_H
#define PANEROSYSTEMCLOUD_H

#include <functional>

#include <QList>
#include <QStringList>
#include <QUrl>

typedef struct _GVolumeMonitor GVolumeMonitor;

/// GIO discovery shared by the sidebar and the read-only KIO worker.
class PaneroSystemCloud
{
public:
    struct Drive {
        QString label;
        QUrl url;   ///< Panero KIO URL, safe to persist in a tab or pin
        QByteArray gioUri;
    };

    explicit PaneroSystemCloud(std::function<void()> changed = {});
    ~PaneroSystemCloud();
    PaneroSystemCloud(const PaneroSystemCloud &) = delete;
    PaneroSystemCloud &operator=(const PaneroSystemCloud &) = delete;

    QList<Drive> mountedDrives() const;
    static QUrl driveUrl(const QByteArray &gioUri);
    static QUrl childUrl(const QUrl &parent, const QString &name);
    static bool pathParts(const QUrl &url, QStringList &parts);

private:
    static void mountChanged(GVolumeMonitor *, void *, void *self);

    GVolumeMonitor *m_monitor;
    std::function<void()> m_changed;
};

#endif // PANEROSYSTEMCLOUD_H

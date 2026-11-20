/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCLOUDUTILS_H
#define PANEROCLOUDUTILS_H

#include <QList>
#include <QString>
#include <QUrl>

class KConfigGroup;

/**
 * Pure helpers of the cloud/server backend (no processes, no widgets), kept
 * separate so they can be unit tested.
 */
namespace PaneroCloudUtils
{
/// A server connection kept in Panero's configuration (never with a password).
struct Server {
    QUrl url;
    QString label;
};

/**
 * Builds a KIO URL for a server connection. @p host may also be pasted as a
 * full URL ("https://cloud.example.com/remote.php/dav"); its host, port, path
 * and user are then taken over unless given explicitly. @p port <= 0 means the
 * protocol default. The folder gets a leading '/'. A password in the input is
 * dropped. Returns an invalid QUrl when no host is given.
 */
QUrl buildServerUrl(const QString &scheme, const QString &host, int port = 0, const QString &folder = QString(),
                    const QString &user = QString());

/// Default label of a server connection: "user@host" or "host" (plus folder name).
QString defaultServerLabel(const QUrl &url);

/// Reads/writes the server list (keys "Servers" and "Labels" of @p group, the
/// same layout as the "[Panero Pins]" group). Passwords are stripped on write.
QList<Server> readServers(const KConfigGroup &group);
void writeServers(KConfigGroup &group, const QList<Server> &servers);

} // namespace PaneroCloudUtils

#endif // PANEROCLOUDUTILS_H

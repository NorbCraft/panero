/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerocloudutils.h"

#include <QFileInfo>

#include <KConfigCore/KConfigGroup>

namespace PaneroCloudUtils
{
QUrl buildServerUrl(const QString &scheme, const QString &host, int port, const QString &folder, const QString &user)
{
    QString h = host.trimmed();
    if (h.isEmpty())
        return QUrl();

    QUrl url;
    if (h.contains(QLatin1String("://"))) {
        // pasted a full address: keep host, port, path and user from it
        const QUrl pasted(h, QUrl::TolerantMode);
        if (!pasted.isValid() || pasted.host().isEmpty())
            return QUrl();
        url.setHost(pasted.host());
        if (pasted.port() > 0)
            url.setPort(pasted.port());
        url.setPath(pasted.path());
        url.setUserName(pasted.userName());
    } else {
        // "host/folder" or "host:port"
        QString path;
        const int slash = h.indexOf(QLatin1Char('/'));
        if (slash >= 0) {
            path = h.mid(slash);
            h = h.left(slash);
        }
        const int at = h.lastIndexOf(QLatin1Char('@'));
        if (at > 0) {
            url.setUserName(h.left(at));
            h = h.mid(at + 1);
        }
        // host:port, but not an IPv6 literal without brackets
        const int colon = h.lastIndexOf(QLatin1Char(':'));
        if (colon > 0 && h.count(QLatin1Char(':')) == 1) {
            bool ok = false;
            const int p = h.mid(colon + 1).toInt(&ok);
            if (ok && p > 0)
                url.setPort(p);
            h = h.left(colon);
        } else if (h.startsWith(QLatin1Char('[')) && h.contains(QLatin1String("]:"))) {
            const int close = h.indexOf(QLatin1String("]:"));
            bool ok = false;
            const int p = h.mid(close + 2).toInt(&ok);
            if (ok && p > 0)
                url.setPort(p);
            h = h.left(close + 1);
        }
        if (h.startsWith(QLatin1Char('[')) && h.endsWith(QLatin1Char(']')))
            h = h.mid(1, h.length() - 2);
        url.setHost(h);
        url.setPath(path);
    }
    url.setScheme(scheme);
    if (url.host().isEmpty())
        return QUrl();

    if (port > 0)
        url.setPort(port);
    const QString f = folder.trimmed();
    if (!f.isEmpty())
        url.setPath(f.startsWith(QLatin1Char('/')) ? f : QLatin1Char('/') + f);
    if (url.path().isEmpty())
        url.setPath(QStringLiteral("/"));
    if (!user.trimmed().isEmpty())
        url.setUserName(user.trimmed());
    url.setPassword(QString());
    return url.isValid() ? url : QUrl();
}

QString defaultServerLabel(const QUrl &url)
{
    QString label = url.host();
    if (!url.userName().isEmpty())
        label = url.userName() + QLatin1Char('@') + label;
    const QString folder = QFileInfo(url.path()).fileName();
    if (!folder.isEmpty())
        label += QLatin1String(" (") + folder + QLatin1Char(')');
    return label;
}

QList<Server> readServers(const KConfigGroup &group)
{
    QList<Server> servers;
    const QStringList urls = group.readEntry("Servers", QStringList());
    const QStringList labels = group.readEntry("Labels", QStringList());
    for (int i = 0; i < urls.count(); ++i) {
        Server s;
        s.url = QUrl(urls.at(i));
        if (!s.url.isValid() || s.url.scheme().isEmpty())
            continue;
        s.url.setPassword(QString());
        s.label = labels.value(i);
        if (s.label.isEmpty())
            s.label = defaultServerLabel(s.url);
        servers << s;
    }
    return servers;
}

void writeServers(KConfigGroup &group, const QList<Server> &servers)
{
    QStringList urls, labels;
    for (const Server &s : servers) {
        QUrl u = s.url;
        u.setPassword(QString()); // never store passwords; KIO/KWallet keep them
        urls << u.toString();
        labels << s.label;
    }
    group.writeEntry("Servers", urls);
    group.writeEntry("Labels", labels);
    group.sync();
}

} // namespace PaneroCloudUtils

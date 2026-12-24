/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerorecentlist.h"

#include <QCryptographicHash>
#include <QHash>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include <algorithm>

namespace PaneroRecentList
{
namespace
{
/// "2026-11-16T10:12:27.853140Z" (GLib writes microseconds; Qt reads milliseconds)
QDateTime timeOf(const QStringRef &text)
{
    static const QRegularExpression fraction(QStringLiteral("(\\.\\d{3})\\d+"));
    QString value = text.toString();
    value.replace(fraction, QStringLiteral("\\1"));
    QDateTime when = QDateTime::fromString(value, Qt::ISODateWithMs);
    if (!when.isValid())
        when = QDateTime::fromString(value, Qt::ISODate);
    return when.toUTC();
}

bool newerFirst(const Item &a, const Item &b)
{
    return a.when > b.when;
}
}

QList<Item> readXbel(const QByteArray &xml, int limit)
{
    QList<Item> items;
    QXmlStreamReader reader(xml);
    Item current;
    bool inBookmark = false;
    while (!reader.atEnd()) {
        const QXmlStreamReader::TokenType token = reader.readNext();
        if (token == QXmlStreamReader::StartElement) {
            if (reader.name() == QLatin1String("bookmark") && reader.namespaceUri().isEmpty()) {
                const QXmlStreamAttributes attributes = reader.attributes();
                current = Item();
                current.url = QUrl(attributes.value(QLatin1String("href")).toString());
                QDateTime when;
                for (const char *name : {"added", "modified", "visited"}) {
                    const QDateTime t = timeOf(attributes.value(QLatin1String(name)));
                    if (t.isValid() && (!when.isValid() || t > when))
                        when = t;
                }
                current.when = when;
                inBookmark = current.url.isLocalFile() && when.isValid();
            } else if (inBookmark && reader.name() == QLatin1String("mime-type")) {
                current.folder = reader.attributes().value(QLatin1String("type")) == QLatin1String("inode/directory");
            }
        } else if (token == QXmlStreamReader::EndElement && reader.name() == QLatin1String("bookmark") && reader.namespaceUri().isEmpty()) {
            if (inBookmark)
                items << current;
            inBookmark = false;
        }
    }
    std::stable_sort(items.begin(), items.end(), newerFirst);
    if (items.size() > limit)
        items.erase(items.begin() + limit, items.end());
    return items;
}

QString mark(const QString &url)
{
    return QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha256).toHex().left(32));
}

QList<Item> merge(const QList<Item> &a, const QList<Item> &b, const QSet<QString> &hidden, const QDateTime &clearedAt, int count)
{
    QHash<QString, Item> byUrl;
    for (const QList<Item> *list : {&a, &b}) {
        for (const Item &item : *list) {
            const QString key = item.url.adjusted(QUrl::StripTrailingSlash).toString();
            if (key.isEmpty() || (clearedAt.isValid() && item.when <= clearedAt) || hidden.contains(key)
                || hidden.contains(mark(key)))
                continue;
            const auto it = byUrl.constFind(key);
            if (it == byUrl.constEnd() || item.when > it->when)
                byUrl.insert(key, item);
        }
    }
    QList<Item> items = byUrl.values();
    std::stable_sort(items.begin(), items.end(), newerFirst);
    if (items.size() > count)
        items.erase(items.begin() + count, items.end());
    return items;
}
}

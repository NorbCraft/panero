/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroresumestore.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

namespace
{
const qint64 Unasked = -2; // the size of a file on a cloud drive
}

PaneroResumeStore::PaneroResumeStore(const QString &file)
    : m_file(file)
{
    if (m_file.isEmpty())
        m_file = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/panero/player-positions.json");
    load();
}

QString PaneroResumeStore::key(const QString &path)
{
    return QFileInfo(path).absoluteFilePath();
}

bool PaneroResumeStore::worthKeeping(qint64 position, qint64 duration)
{
    if (duration < MinimumLength || position < 10 * 1000)
        return false;
    // the last 2 % (at least 20 s) count as watched to the end
    const qint64 end = qMax<qint64>(20 * 1000, duration / 50);
    return position < duration - end;
}

qint64 PaneroResumeStore::position(const QString &path) const
{
    const auto it = m_entries.constFind(key(path));
    if (it == m_entries.constEnd())
        return 0;
    // kept without its size on a cloud drive: asking for it could take long, or for ever
    if (it->size == Unasked && PaneroSlowPaths::isSlowPath(path))
        return it->position;
    const QFileInfo info(path);
    if (!info.isFile() || info.size() != it->size || info.lastModified().toMSecsSinceEpoch() != it->changed)
        return 0; // another file under the same name
    return it->position;
}

void PaneroResumeStore::remember(const QString &path, qint64 position, qint64 duration)
{
    if (!worthKeeping(position, duration)) {
        if (m_entries.contains(key(path)))
            forget(path);
        return;
    }
    Entry entry;
    entry.position = position;
    if (PaneroSlowPaths::isSlowPath(path)) {
        entry.size = Unasked;
    } else {
        const QFileInfo info(path);
        if (!info.isFile())
            return;
        entry.size = info.size();
        entry.changed = info.lastModified().toMSecsSinceEpoch();
    }
    entry.saved = QDateTime::currentMSecsSinceEpoch();
    m_entries.insert(key(path), entry);
    if (m_entries.size() > MaximumFiles) {
        QList<QPair<qint64, QString>> ages;
        for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it)
            ages.append(qMakePair(it->saved, it.key()));
        std::sort(ages.begin(), ages.end());
        for (int i = 0; i < ages.size() - MaximumFiles; ++i)
            m_entries.remove(ages.at(i).second);
    }
    save();
}

void PaneroResumeStore::forget(const QString &path)
{
    if (m_entries.remove(key(path)))
        save();
}

void PaneroResumeStore::clear()
{
    m_entries.clear();
    save();
}

void PaneroResumeStore::load()
{
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonArray files = QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("files")).toArray();
    for (const QJsonValue &value : files) {
        const QJsonObject object = value.toObject();
        const QString path = object.value(QStringLiteral("path")).toString();
        if (path.isEmpty())
            continue;
        Entry entry;
        // positions and times are whole milliseconds, kept as strings (JSON numbers are doubles)
        entry.position = object.value(QStringLiteral("position")).toString().toLongLong();
        entry.size = object.value(QStringLiteral("size")).toString().toLongLong();
        entry.changed = object.value(QStringLiteral("changed")).toString().toLongLong();
        entry.saved = object.value(QStringLiteral("saved")).toString().toLongLong();
        if (entry.position > 0)
            m_entries.insert(path, entry);
    }
}

void PaneroResumeStore::save() const
{
    QJsonArray files;
    for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) {
        QJsonObject object;
        object.insert(QStringLiteral("path"), it.key());
        object.insert(QStringLiteral("position"), QString::number(it->position));
        object.insert(QStringLiteral("size"), QString::number(it->size));
        object.insert(QStringLiteral("changed"), QString::number(it->changed));
        object.insert(QStringLiteral("saved"), QString::number(it->saved));
        files.append(object);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("files"), files);
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile file(m_file);
    if (!file.open(QIODevice::WriteOnly))
        return;
    // the names of watched files are the owner's business
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    file.commit();
}

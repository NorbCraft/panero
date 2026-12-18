/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromediaplaylist.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QMimeDatabase>

#include <algorithm>

namespace
{
QString mimeName(const QString &path)
{
    static const QMimeDatabase database;
    return database.mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
}
}

PaneroMediaPlaylist::PaneroMediaPlaylist(const QStringList &paths)
{
    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (info.isFile())
            m_files.append(info.absoluteFilePath());
    }
    if (m_files.size() == 1) {
        const QString only = m_files.first();
        const QStringList folder = folderFiles(QFileInfo(only).absolutePath());
        if (folder.contains(only))
            m_files = folder;
    }
    if (!paths.isEmpty() && !m_files.isEmpty())
        m_index = qMax(0, m_files.indexOf(QFileInfo(paths.first()).absoluteFilePath()));
}

PaneroMediaPlaylist PaneroMediaPlaylist::named(const QStringList &paths)
{
    PaneroMediaPlaylist list;
    for (const QString &path : paths) {
        // QDir::cleanPath and QFileInfo::absoluteFilePath of an absolute path work on the text only
        const QString absolute = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
        if (!absolute.isEmpty() && !list.m_files.contains(absolute))
            list.m_files.append(absolute);
    }
    if (!list.m_files.isEmpty())
        list.m_index = 0;
    return list;
}

bool PaneroMediaPlaylist::isMedia(const QString &path)
{
    const QString name = mimeName(path);
    // playlists (audio/x-mpegurl …) are lists, not media
    if (name.contains(QLatin1String("mpegurl")) || name.contains(QLatin1String("scpls")) || name == QLatin1String("video/x-ms-asx"))
        return false;
    return name.startsWith(QLatin1String("audio/")) || name.startsWith(QLatin1String("video/")) || name == QLatin1String("application/ogg")
        || name == QLatin1String("application/vnd.rn-realmedia");
}

bool PaneroMediaPlaylist::isAudio(const QString &path)
{
    const QString name = mimeName(path);
    return isMedia(path) && (name.startsWith(QLatin1String("audio/")) || name == QLatin1String("application/ogg"));
}

QStringList PaneroMediaPlaylist::folderFiles(const QString &folder)
{
    QStringList files;
    const QDir dir(folder);
    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Readable, QDir::NoSort);
    for (const QFileInfo &entry : entries) {
        if (isMedia(entry.fileName()))
            files.append(entry.absoluteFilePath());
    }
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(files.begin(), files.end(), [&collator](const QString &a, const QString &b) {
        const int order = collator.compare(QFileInfo(a).fileName(), QFileInfo(b).fileName());
        return order != 0 ? order < 0 : a < b;
    });
    return files;
}

QString PaneroMediaPlaylist::current() const
{
    return m_index >= 0 && m_index < m_files.size() ? m_files.at(m_index) : QString();
}

bool PaneroMediaPlaylist::next()
{
    if (!hasNext())
        return false;
    ++m_index;
    return true;
}

bool PaneroMediaPlaylist::previous()
{
    if (!hasPrevious())
        return false;
    --m_index;
    return true;
}

bool PaneroMediaPlaylist::select(const QString &path)
{
    const int at = m_files.indexOf(QFileInfo(path).absoluteFilePath());
    if (at < 0)
        return false;
    m_index = at;
    return true;
}

void PaneroMediaPlaylist::removeCurrent()
{
    if (m_index < 0 || m_index >= m_files.size())
        return;
    m_files.removeAt(m_index);
    if (m_index >= m_files.size())
        m_index = m_files.size() - 1;
}

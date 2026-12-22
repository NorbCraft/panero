/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMEDIAPLAYLIST_H
#define PANEROMEDIAPLAYLIST_H

#include <QStringList>

/**
 * What Panero Player plays next (TOOLS-SPEC §3: the folder is the playlist).
 * Opened with several files, those files in their order; opened with one,
 * the audio and video files of its folder in natural order (2 before 10).
 * Files are recognised by their name, never by reading them.
 */
class PaneroMediaPlaylist
{
public:
    PaneroMediaPlaylist() = default;
    /// The list for @p paths, starting at the first of them.
    explicit PaneroMediaPlaylist(const QStringList &paths);

    /// The list of @p paths as given (made absolute), starting at the first,
    /// without touching the disk: the window starts playing at once and the
    /// folder is read on a worker (a file on a slow or stopped drive must not
    /// hold the window).
    static PaneroMediaPlaylist named(const QStringList &paths);

    static bool isMedia(const QString &path);
    static bool isAudio(const QString &path);
    /// The audio and video files in @p folder, in natural order.
    static QStringList folderFiles(const QString &folder);

    QStringList files() const
    {
        return m_files;
    }
    int count() const
    {
        return m_files.size();
    }
    int index() const
    {
        return m_index;
    }
    QString current() const;
    bool hasNext() const
    {
        return m_index + 1 < m_files.size();
    }
    bool hasPrevious() const
    {
        return m_index > 0;
    }
    /// Moves on; false at either end (the list does not wrap).
    bool next();
    bool previous();
    /// Makes @p path current; false when it is not in the list.
    bool select(const QString &path);
    /// Drops the current file (it was deleted or cannot be played).
    void removeCurrent();

private:
    QStringList m_files;
    int m_index = -1;
};

#endif // PANEROMEDIAPLAYLIST_H

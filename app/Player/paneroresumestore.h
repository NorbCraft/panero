/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERORESUMESTORE_H
#define PANERORESUMESTORE_H

#include <QDateTime>
#include <QHash>
#include <QString>

/**
 * Where Panero Player stopped in long files (TOOLS-SPEC §3: resume for files
 * over 5 minutes). One small JSON file in Panero's data folder, readable by
 * the owner only (it names files that were watched). A place is kept only
 * while the file is the same (size and time of change) and is dropped when
 * the file was played to its end; at most 200 files, the oldest go first.
 * Files on a cloud drive are known by their path alone: nothing is asked there.
 */
class PaneroResumeStore
{
public:
    /// Files at least this long are resumed (5 minutes).
    static const qint64 MinimumLength = 5 * 60 * 1000;
    static const int MaximumFiles = 200;

    /// @p file is the store's JSON file; empty = Panero's data folder.
    explicit PaneroResumeStore(const QString &file = QString());

    /// Where to start @p path: the kept place, or 0.
    qint64 position(const QString &path) const;
    /// Keeps @p position of @p path (@p duration long), or forgets the file
    /// when it is short, at its start or at its end. Writes the file.
    void remember(const QString &path, qint64 position, qint64 duration);
    void forget(const QString &path);
    /// Forgets every file.
    void clear();
    /// Whether a place at @p position of a @p duration long file is kept.
    static bool worthKeeping(qint64 position, qint64 duration);
    QString fileName() const
    {
        return m_file;
    }

private:
    struct Entry {
        qint64 position = 0;
        qint64 size = -1;
        qint64 changed = 0; // ms since the epoch
        qint64 saved = 0;
    };
    void load();
    void save() const;
    static QString key(const QString &path);

    QString m_file;
    QHash<QString, Entry> m_entries;
};

#endif // PANERORESUMESTORE_H

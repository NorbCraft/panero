/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofilesession.h"

PaneroFileSession::PaneroFileSession(const QStringList &paths, int current, QObject *parent)
    : QObject(parent)
    , m_paths(paths)
    , m_current(paths.isEmpty() ? -1 : qBound(0, current, paths.size() - 1))
{
}

void PaneroFileSession::setCurrent(int row)
{
    if (isValidRow(row))
        m_current = row;
}

int PaneroFileSession::insertAfter(int row, const QString &path)
{
    const int existing = m_paths.indexOf(path);
    if (existing >= 0)
        return existing;
    const int at = isValidRow(row) ? row + 1 : m_paths.size();
    m_paths.insert(at, path);
    if (m_current >= at)
        ++m_current;
    else if (m_current < 0)
        m_current = at;
    return at;
}

int PaneroFileSession::insertAt(int row, const QString &path)
{
    const int existing = m_paths.indexOf(path);
    if (existing >= 0)
        return existing;
    const int at = qBound(0, row, int(m_paths.size()));
    m_paths.insert(at, path);
    if (m_current >= at)
        ++m_current;
    else if (m_current < 0)
        m_current = at;
    return at;
}

void PaneroFileSession::setMarks(const QSet<QString> &marks)
{
    m_marks.clear();
    for (const QString &path : qAsConst(m_paths)) {
        if (marks.contains(path))
            m_marks.insert(path);
    }
}

bool PaneroFileSession::toggleMark(int row)
{
    if (!isValidRow(row))
        return false;
    const QString &path = m_paths.at(row);
    const bool marked = !m_marks.remove(path);
    if (marked)
        m_marks.insert(path);
    return marked;
}

bool PaneroFileSession::beginDelete(const QString &path)
{
    if (deletePending() || !m_paths.contains(path))
        return false;
    m_pendingDelete = path;
    return true;
}

PaneroFileSession::DeleteOutcome PaneroFileSession::remove(const QStringList &paths)
{
    const QSet<QString> gone(paths.cbegin(), paths.cend());
    const QString shown = currentPath();
    QStringList left;
    int current = 0; // the one that takes its place
    for (int row = 0; row < m_paths.size(); ++row) {
        if (gone.contains(m_paths.at(row)))
            continue;
        if (row < m_current)
            ++current;
        left.append(m_paths.at(row));
    }
    if (left.size() == m_paths.size())
        return DeleteOutcome::Kept;
    m_paths = left;
    m_marks -= gone;
    if (gone.contains(m_pendingDelete))
        m_pendingDelete.clear();
    m_current = qMin(current, m_paths.size() - 1); // -1: none left
    if (m_paths.isEmpty())
        return DeleteOutcome::Emptied;
    return gone.contains(shown) ? DeleteOutcome::CurrentRemoved : DeleteOutcome::Removed;
}

PaneroFileSession::DeleteOutcome PaneroFileSession::finishDelete(const QString &path, bool removed)
{
    if (m_pendingDelete != path)
        return DeleteOutcome::Ignored;
    m_pendingDelete.clear();
    const int row = m_paths.indexOf(path);
    if (!removed || row < 0)
        return DeleteOutcome::Kept;
    m_paths.removeAt(row);
    m_marks.remove(path);
    if (m_paths.isEmpty()) {
        m_current = -1;
        return DeleteOutcome::Emptied;
    }
    if (row == m_current) {
        // The photo that took its place, or the new last one.
        m_current = qMin(row, m_paths.size() - 1);
        return DeleteOutcome::CurrentRemoved;
    }
    if (row < m_current)
        --m_current;
    return DeleteOutcome::Removed;
}

QStringList PaneroFileSession::byDistanceFrom(int row) const
{
    QStringList ordered;
    if (m_paths.isEmpty())
        return ordered;
    row = qBound(0, row, m_paths.size() - 1);
    ordered.append(m_paths.at(row));
    for (int distance = 1; ordered.size() < m_paths.size(); ++distance) {
        if (row + distance < m_paths.size())
            ordered.append(m_paths.at(row + distance));
        if (row - distance >= 0)
            ordered.append(m_paths.at(row - distance));
    }
    return ordered;
}

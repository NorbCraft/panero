/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroviewersession.h"

PaneroViewerSession::PaneroViewerSession(const QStringList &paths, int current, QObject *parent)
    : QObject(parent)
    , m_paths(paths)
    , m_current(paths.isEmpty() ? -1 : qBound(0, current, paths.size() - 1))
{
}

void PaneroViewerSession::setCurrent(int row)
{
    if (isValidRow(row))
        m_current = row;
}

int PaneroViewerSession::insertAfter(int row, const QString &path)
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

int PaneroViewerSession::insertAt(int row, const QString &path)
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

void PaneroViewerSession::setMarks(const QSet<QString> &marks)
{
    m_marks.clear();
    for (const QString &path : qAsConst(m_paths)) {
        if (marks.contains(path))
            m_marks.insert(path);
    }
}

bool PaneroViewerSession::toggleMark(int row)
{
    if (!isValidRow(row))
        return false;
    const QString &path = m_paths.at(row);
    const bool marked = !m_marks.remove(path);
    if (marked)
        m_marks.insert(path);
    return marked;
}

bool PaneroViewerSession::beginDelete(const QString &path)
{
    if (deletePending() || !m_paths.contains(path))
        return false;
    m_pendingDelete = path;
    return true;
}

PaneroViewerSession::DeleteOutcome PaneroViewerSession::finishDelete(const QString &path, bool removed)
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

QStringList PaneroViewerSession::byDistanceFrom(int row) const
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

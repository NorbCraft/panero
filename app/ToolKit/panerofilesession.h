/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFILESESSION_H
#define PANEROFILESESSION_H

#include <QObject>
#include <QSet>
#include <QStringList>

/**
 * The photos of one viewer window: their order, the current photo, the
 * marks and a pending deletion. No widgets and no file access, so the rules
 * (which photo follows a deletion, which marks belong to the session, where
 * to return in the panel) are unit-tested without a display.
 */
class PaneroFileSession : public QObject
{
    Q_OBJECT

public:
    explicit PaneroFileSession(const QStringList &paths, int current, QObject *parent = nullptr);

    const QStringList &paths() const { return m_paths; }
    int count() const { return m_paths.size(); }
    bool isEmpty() const { return m_paths.isEmpty(); }
    /// The current row, or -1 when no photo remains.
    int current() const { return m_current; }
    QString currentPath() const { return m_paths.value(m_current); }
    QString pathAt(int row) const { return m_paths.value(row); }
    bool isValidRow(int row) const { return row >= 0 && row < m_paths.size(); }
    void setCurrent(int row);
    /// Adds @p path after @p row (a saved copy) and returns its row; the
    /// current photo stays the same. A path already present is not added.
    int insertAfter(int row, const QString &path);
    /// Puts @p path back at @p row (0 = first); returns its row (D-046: a photo restored from the Trash).
    int insertAt(int row, const QString &path);

    const QSet<QString> &marks() const { return m_marks; }
    bool isMarked(int row) const { return isValidRow(row) && m_marks.contains(m_paths.at(row)); }
    /// Keeps the marks of @p marks that belong to this session (panel sync).
    void setMarks(const QSet<QString> &marks);
    /// Toggles the mark of @p row and returns the new state.
    bool toggleMark(int row);

    /// Starts deleting @p path; false while another deletion is pending.
    bool beginDelete(const QString &path);
    bool deletePending() const { return !m_pendingDelete.isEmpty(); }
    QString pendingDelete() const { return m_pendingDelete; }

    enum class DeleteOutcome {
        Ignored, ///< not the pending deletion
        Kept, ///< the deletion failed or was cancelled
        Removed, ///< another photo was removed; the current one stays
        CurrentRemoved, ///< the current photo was removed; current() is its successor
        Emptied, ///< no photo remains
    };
    DeleteOutcome finishDelete(const QString &path, bool removed);

    /// Takes out what is no longer there (deleted by another program).
    DeleteOutcome remove(const QStringList &paths);

    /// The photos ordered by distance from @p row: row, row + 1, row - 1, …
    /// Used to return the panel cursor to the closest remaining photo.
    QStringList byDistanceFrom(int row) const;

private:
    QStringList m_paths;
    QSet<QString> m_marks;
    QString m_pendingDelete;
    int m_current = -1;
};

#endif // PANEROFILESESSION_H

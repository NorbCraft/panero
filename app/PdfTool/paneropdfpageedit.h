/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPDFPAGEEDIT_H
#define PANEROPDFPAGEEDIT_H

#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

/**
 * The pages of Panero PDF's Pages mode (Phase 26, TOOLS-SPEC §2.1 DOC-3)
 * while they are changed: which page of which file comes where, turned by
 * how much. Nothing is written until Save, when qpdf makes the new file from
 * this list (the open file stays the primary input, so its outline and
 * information are kept). Undo and Redo go back and forth between the states.
 * No widgets and no processes here, so it is tested on its own.
 */
class PaneroPdfPageEdit
{
public:
    struct Page {
        Page() = default;
        Page(int source_, int page_, int turns_)
            : source(source_)
            , page(page_)
            , turns(turns_)
        {
        }
        int source = 0; ///< 0: the open file; others: inserted files
        int page = 0; ///< in its file, 0-based
        int turns = 0; ///< quarter turns clockwise added, 0–3
        bool operator==(const Page &other) const
        {
            return source == other.source && page == other.page && turns == other.turns;
        }
    };

    /// Starts over with @p pageCount pages of @p path.
    void reset(const QString &path, int pageCount);

    const QVector<Page> &pages() const { return m_pages; }
    int count() const { return m_pages.size(); }
    QString source(int index) const { return m_sources.value(index); }
    QStringList sources() const { return m_sources; }
    /// The pages differ from the file as it is.
    bool isChanged() const;

    /// Turns the pages at @p rows by @p quarterTurns (negative: to the left).
    void rotate(const QList<int> &rows, int quarterTurns);
    /// Removes the pages at @p rows; refused (false) when no page would be left.
    bool remove(const QList<int> &rows);
    /// Moves the pages at @p rows, in their order, to stand before the page now at
    /// @p before (count(): to the end). Returns the new rows of the moved pages.
    QList<int> move(const QList<int> &rows, int before);
    /// Inserts @p pageCount pages of @p path before @p before. Returns their rows.
    QList<int> insert(int before, const QString &path, int pageCount);

    /// The list as it was in an earlier window (one step of Undo): @p sources[0] is the open
    /// file. False, and nothing changed, when a page's file is not among them.
    bool restore(const QStringList &sources, const QVector<Page> &pages);

    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    void undo();
    void redo();

    /// qpdf's arguments to write the pages at @p rows (all when empty) into
    /// @p output: `primary --pages . 3,1-2 other.pdf 1-4 -- --rotate=+90:2 output`.
    QStringList qpdfArguments(const QString &output, const QList<int> &rows = QList<int>()) const;
    /// The parts of a split before each row in @p starts (sorted, from 1): the rows of each part.
    QList<QList<int>> splitAt(const QList<int> &starts) const;

private:
    void remember();

    QStringList m_sources;
    QVector<Page> m_pages;
    QVector<QVector<Page>> m_undo;
    QVector<QVector<Page>> m_redo;
    int m_originalCount = 0;
};

#endif // PANEROPDFPAGEEDIT_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropdfpageedit.h"

#include <algorithm>

namespace
{
/// "3,1-2,7": the 1-based page numbers, runs written as ranges.
QString pageList(const QVector<int> &pages)
{
    QStringList parts;
    int i = 0;
    while (i < pages.size()) {
        int j = i;
        while (j + 1 < pages.size() && pages[j + 1] == pages[j] + 1)
            ++j;
        parts << (i == j ? QString::number(pages[i] + 1) : QStringLiteral("%1-%2").arg(pages[i] + 1).arg(pages[j] + 1));
        i = j + 1;
    }
    return parts.join(QLatin1Char(','));
}

QList<int> sortedUnique(QList<int> rows, int count)
{
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    rows.erase(std::remove_if(rows.begin(), rows.end(), [count](int row) {
                   return row < 0 || row >= count;
               }),
               rows.end());
    return rows;
}
}

void PaneroPdfPageEdit::reset(const QString &path, int pageCount)
{
    m_sources = QStringList{path};
    m_pages.clear();
    m_pages.reserve(pageCount);
    for (int i = 0; i < pageCount; ++i)
        m_pages.append(Page{0, i, 0});
    m_undo.clear();
    m_redo.clear();
    m_originalCount = pageCount;
}

bool PaneroPdfPageEdit::isChanged() const
{
    if (m_pages.size() != m_originalCount)
        return true;
    for (int i = 0; i < m_pages.size(); ++i) {
        const Page &p = m_pages[i];
        if (p.source != 0 || p.page != i || p.turns != 0)
            return true;
    }
    return false;
}

void PaneroPdfPageEdit::remember()
{
    m_undo.append(m_pages);
    m_redo.clear();
}

bool PaneroPdfPageEdit::restore(const QStringList &sources, const QVector<Page> &pages)
{
    if (pages.isEmpty() || sources.isEmpty() || sources.first() != m_sources.value(0))
        return false;
    for (const Page &page : pages) {
        if (page.source < 0 || page.source >= sources.size() || page.page < 0 || page.turns < 0 || page.turns > 3
            || (page.source == 0 && page.page >= m_originalCount))
            return false;
    }
    remember();
    m_sources = sources;
    m_pages = pages;
    return true;
}

void PaneroPdfPageEdit::rotate(const QList<int> &rows, int quarterTurns)
{
    const QList<int> chosen = sortedUnique(rows, m_pages.size());
    if (chosen.isEmpty() || quarterTurns % 4 == 0)
        return;
    remember();
    for (int row : chosen)
        m_pages[row].turns = ((m_pages[row].turns + quarterTurns) % 4 + 4) % 4;
}

bool PaneroPdfPageEdit::remove(const QList<int> &rows)
{
    const QList<int> chosen = sortedUnique(rows, m_pages.size());
    if (chosen.isEmpty() || chosen.size() >= m_pages.size())
        return false;
    remember();
    for (int i = chosen.size() - 1; i >= 0; --i)
        m_pages.removeAt(chosen[i]);
    return true;
}

QList<int> PaneroPdfPageEdit::move(const QList<int> &rows, int before)
{
    const QList<int> chosen = sortedUnique(rows, m_pages.size());
    if (chosen.isEmpty())
        return {};
    before = qBound(0, before, m_pages.size());
    QVector<Page> moved;
    QVector<Page> rest;
    int target = before;
    for (int i = 0; i < m_pages.size(); ++i) {
        if (chosen.contains(i)) {
            moved.append(m_pages[i]);
            if (i < before)
                --target; // the place moves up with each page taken from above it
        } else {
            rest.append(m_pages[i]);
        }
    }
    QVector<Page> result = rest.mid(0, target);
    result += moved;
    result += rest.mid(target);
    QList<int> newRows;
    for (int i = 0; i < moved.size(); ++i)
        newRows.append(target + i);
    if (result == m_pages)
        return newRows;
    remember();
    m_pages = result;
    return newRows;
}

QList<int> PaneroPdfPageEdit::insert(int before, const QString &path, int pageCount)
{
    if (pageCount <= 0)
        return {};
    before = qBound(0, before, m_pages.size());
    int source = m_sources.indexOf(path);
    if (source < 0) {
        m_sources.append(path);
        source = m_sources.size() - 1;
    }
    remember();
    QList<int> rows;
    for (int i = 0; i < pageCount; ++i) {
        m_pages.insert(before + i, Page{source, i, 0});
        rows.append(before + i);
    }
    return rows;
}

void PaneroPdfPageEdit::undo()
{
    if (m_undo.isEmpty())
        return;
    m_redo.append(m_pages);
    m_pages = m_undo.takeLast();
}

void PaneroPdfPageEdit::redo()
{
    if (m_redo.isEmpty())
        return;
    m_undo.append(m_pages);
    m_pages = m_redo.takeLast();
}

QStringList PaneroPdfPageEdit::qpdfArguments(const QString &output, const QList<int> &rows) const
{
    QList<int> chosen = rows.isEmpty() ? QList<int>() : sortedUnique(rows, m_pages.size());
    if (rows.isEmpty()) {
        for (int i = 0; i < m_pages.size(); ++i)
            chosen.append(i);
    }
    // The open file is the primary input ("."): its outline and information stay. A new PDF
    // of some pages starts empty: the bookmarks name chapters that are not in it, and the
    // files attached to the whole document may not be meant for who gets it (review 6-16).
    const bool whole = rows.isEmpty();
    QStringList args{whole ? m_sources.value(0) : QStringLiteral("--empty"), QStringLiteral("--pages")};
    int i = 0;
    while (i < chosen.size()) {
        const int source = m_pages[chosen[i]].source;
        QVector<int> pages;
        while (i < chosen.size() && m_pages[chosen[i]].source == source) {
            pages.append(m_pages[chosen[i]].page);
            ++i;
        }
        args << (whole && source == 0 ? QStringLiteral(".") : m_sources.value(source)) << pageList(pages);
    }
    args << QStringLiteral("--");
    // the turns, on the pages of the output (qpdf adds them to a page's own /Rotate)
    for (int turns = 1; turns <= 3; ++turns) {
        QVector<int> turned;
        for (int out = 0; out < chosen.size(); ++out) {
            if (m_pages[chosen[out]].turns == turns)
                turned.append(out);
        }
        if (!turned.isEmpty())
            args << QStringLiteral("--rotate=+%1:%2").arg(turns * 90).arg(pageList(turned));
    }
    args << output;
    return args;
}

QList<QList<int>> PaneroPdfPageEdit::splitAt(const QList<int> &starts) const
{
    QList<int> cuts = sortedUnique(starts, m_pages.size());
    cuts.removeAll(0);
    QList<QList<int>> parts;
    int from = 0;
    cuts.append(m_pages.size());
    for (int cut : qAsConst(cuts)) {
        QList<int> part;
        for (int row = from; row < cut; ++row)
            part.append(row);
        if (!part.isEmpty())
            parts.append(part);
        from = cut;
    }
    return parts;
}

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROEDITSESSION_H
#define PANEROEDITSESSION_H

#include "paneroeditrecipe.h"

#include <QObject>
#include <QVector>

/**
 * The edit of one photo: the current recipe, its undo history and whether
 * it differs from the last saved state. No widgets; the editor panel shows
 * and changes it.
 */
class PaneroEditSession : public QObject
{
    Q_OBJECT

public:
    explicit PaneroEditSession(QObject *parent = nullptr);

    /// Starts a new edit at @p recipe with an empty history.
    void start(const PaneroEditRecipe &recipe = PaneroEditRecipe());
    const PaneroEditRecipe &recipe() const { return m_recipe; }
    bool dirty() const { return !(m_recipe == m_saved); }
    bool canUndo() const { return m_position > 0; }
    bool canRedo() const { return m_position + 1 < m_history.size(); }

    /// Sets the recipe. A committed change becomes an undo step; an
    /// uncommitted one (a slider being dragged) does not.
    void change(const PaneroEditRecipe &recipe, bool committed = true);
    bool undo();
    bool redo();
    /// The undo step the edit is at (0: where it started).
    int position() const { return m_position; }
    /// Goes back to step @p position and forgets the steps after it.
    bool revertTo(int position);
    void markSaved();

Q_SIGNALS:
    void changed();

private:
    PaneroEditRecipe m_recipe;
    PaneroEditRecipe m_saved;
    QVector<PaneroEditRecipe> m_history;
    int m_position = 0;
};

#endif // PANEROEDITSESSION_H

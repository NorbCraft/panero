/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroeditsession.h"

PaneroEditSession::PaneroEditSession(QObject *parent)
    : QObject(parent)
{
    start();
}

void PaneroEditSession::start(const PaneroEditRecipe &recipe)
{
    m_recipe = m_saved = recipe;
    m_history = {recipe};
    m_position = 0;
}

void PaneroEditSession::change(const PaneroEditRecipe &recipe, bool committed)
{
    m_recipe = recipe;
    if (committed && !(recipe == m_history.at(m_position))) {
        m_history.resize(m_position + 1);
        m_history.append(recipe);
        ++m_position;
    }
    Q_EMIT changed();
}

bool PaneroEditSession::undo()
{
    if (!canUndo())
        return false;
    m_recipe = m_history.at(--m_position);
    Q_EMIT changed();
    return true;
}

bool PaneroEditSession::redo()
{
    if (!canRedo())
        return false;
    m_recipe = m_history.at(++m_position);
    Q_EMIT changed();
    return true;
}

void PaneroEditSession::markSaved()
{
    m_saved = m_recipe;
    Q_EMIT changed();
}

bool PaneroEditSession::revertTo(int position)
{
    if (position < 0 || position >= m_history.size())
        return false;
    m_position = position;
    m_recipe = m_history.at(position);
    m_history.resize(position + 1);
    Q_EMIT changed();
    return true;
}

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPROGRAMTOOLHOST_H
#define PANEROPROGRAMTOOLHOST_H

#include "Tools/panerotoolhost.h"

/**
 * The program's side of PaneroToolHost: a tool plugin's Undo steps go to
 * PaneroUndo (the one Undo of the panel and Photos, D-046) and its running
 * operations to PaneroActivity. One for the whole program (main.cpp).
 */
class PaneroProgramToolHost : public PaneroToolHost
{
public:
    void recordUndo(const QString &text, const std::function<void()> &undo) override;
    QAction *createUndoAction(QWidget *window) override;
    void showActivity(const QString &key, const QString &name, int percent, const std::function<void()> &cancel) override;
    void endActivity(const QString &key, bool inPlace, const QString &name, const QString &show, const QString &error) override;
};

#endif // PANEROPROGRAMTOOLHOST_H

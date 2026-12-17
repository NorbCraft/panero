/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTOOLHOST_H
#define PANEROTOOLHOST_H

#include <QString>

#include <functional>

class QAction;
class QWidget;

/**
 * What the Panero program offers a tool plugin (dev/ARCHITECTURE.md section 7,
 * "Undo and Activity hooks"): Panero's one Undo and the Activity list live in
 * the program, and a plugin has its own copy of every static library, so it
 * reaches them through this interface. PaneroTools gives it to each plugin
 * when the plugin is loaded (PaneroToolPlugin::setHost).
 */
class PaneroToolHost
{
public:
    virtual ~PaneroToolHost() = default;

    /// A step of Panero's one Undo (Ctrl+Z in the panel, in Photos and in the
    /// tools) named @p text ("Undo: Pages of Report.pdf"); @p undo runs when it is chosen.
    virtual void recordUndo(const QString &text, const std::function<void()> &undo) = 0;
    /// An action for @p window that triggers Panero's one Undo, with its text and state.
    virtual QAction *createUndoAction(QWidget *window) = 0;

    /// A running operation in the Activity list under @p key; @p percent -1 when
    /// unknown; @p cancel empty when it cannot be cancelled.
    virtual void showActivity(const QString &key, const QString &name, int percent, const std::function<void()> &cancel) = 0;
    /// The operation under @p key ended: it leaves the running list and goes to the
    /// history as @p name, "Changed" when @p inPlace (a file was changed) or else
    /// "Created"; @p error is empty when it succeeded; @p show is the file to show.
    virtual void endActivity(const QString &key, bool inPlace, const QString &name, const QString &show, const QString &error) = 0;
};

#endif // PANEROTOOLHOST_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROONEPANEL_H
#define PANEROONEPANEL_H

class KActionCollection;
class KToggleAction;
class QObject;

/**
 * One-panel mode (D-024): the "One Panel" switch (toolbar, View menu, Ctrl+Alt+O,
 * first-start assistant). KrusaderView hides the second panel, the function-key
 * bar becomes the one-panel bar and F5/F6 ask for a destination folder.
 */
namespace PaneroOnePanel
{
/// Creates the "panero one panel" toggle in @p collection (checked as saved).
void setupActions(KActionCollection *collection, QObject *parent);
/// The toggle (nullptr before setupActions).
KToggleAction *action();
/// The saved choice ("Panero" / "One Panel").
bool saved();
/// Switches the running window (also updates the toggle); saves the choice.
void apply(bool onePanel);
}

#endif // PANEROONEPANEL_H

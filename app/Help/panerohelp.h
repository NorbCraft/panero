/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROHELP_H
#define PANEROHELP_H

class KXmlGuiWindow;
class QWidget;

/**
 * App-wide help (D-024): Help > Keyboard Shortcuts (F1), What's New, Report a
 * Problem; Settings > Export Settings / Import Settings.
 */
namespace PaneroHelp
{
/// The actions of the Help and Settings menus (from KrActions::setupActions, before createGUI).
void setupActions(KXmlGuiWindow *window);

/// main(): before the configuration is created or imported - a profile without Panero settings yet?
bool isNewProfile();

/// main(): after the main window was created - result of a settings import, What's New once after an update.
void afterStart(QWidget *mainWindow, bool newProfile);
}

#endif // PANEROHELP_H

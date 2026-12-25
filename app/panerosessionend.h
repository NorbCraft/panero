/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSESSIONEND_H
#define PANEROSESSIONEND_H

/**
 * The desktop ends the session (log out, restart, shut down) and lets programs ask first:
 * X11 sessions (XSMP). With unsaved work in Photos, a PDF or Panero Text the user may stop it.
 * On Wayland the desktop asks itself (PaneroInhibit); what is not saved is kept either way
 * (PaneroUnsaved, Panero Text's recovery) (review 3-8).
 * Windows gives a program a few seconds for its answer and shows no window of its own over
 * the screen: Panero says no at once with the reason, and Windows names both and lets the
 * user choose between Cancel and Shut Down Anyway.
 */
namespace PaneroSessionEnd
{
/// Once for each process, before its first window.
void install();
/// The user stopped the end of the session that is being asked about.
bool stopped();
}

#endif // PANEROSESSIONEND_H

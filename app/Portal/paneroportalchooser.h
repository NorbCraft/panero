/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPORTALCHOOSER_H
#define PANEROPORTALCHOOSER_H

/**
 * `panero --portal-chooser` (FM-8): Panero's chooser in its own window for
 * another program's Open or Save dialog. `panero-portal` starts it, writes the
 * request (one JSON object, PaneroPortal::chooserRequest) to its input and
 * reads two lines from its output:
 *     PANERO-CHOOSER shown
 *     PANERO-CHOOSER result {"response":0,"paths":[…],"filter":0}
 * ("response":1 when cancelled). Any other output is ignored. The request's
 * "owner" is panero-portal's process id: when it is no longer the parent,
 * nobody waits for the answer and the chooser ends.
 */
namespace PaneroPortalChooser
{
/// Runs the chooser until it is answered; returns the exit code.
int run();
}

#endif // PANEROPORTALCHOOSER_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSENDMAIL_H
#define PANEROSENDMAIL_H

#include <QStringList>

class QWidget;

/**
 * Send by E-mail… (FM-10, TOOLS-SPEC §5.6): the files go to the desktop's
 * mail program as attachments through `xdg-email --attach`. Photos are
 * offered as smaller copies (E-mail size, 1600 px, PH-3; without the place
 * they were taken) when everything is over 10 MB; over 20 MB without photos
 * to shrink, Panero warns first. When the desktop's mail program cannot take
 * attachments (none, or a web mail), Panero says so and offers to show the
 * files marked in a panel, so they can be attached by hand. Folders cannot
 * be attached. The smaller copies are kept in Panero's cache for two days
 * (the mail program reads them after Panero hands them over).
 */
namespace PaneroSendMail
{
/// The desktop's mail program when it takes attachments from xdg-email
/// (Thunderbird, Evolution, KMail, Claws Mail …), else empty: its name.
QString attachingMailer();
/// Whether a mail program (its desktop entry name or command) takes attachments.
bool takesAttachments(const QString &program);
void send(QWidget *window, const QStringList &paths);
}

#endif // PANEROSENDMAIL_H

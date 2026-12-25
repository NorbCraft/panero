/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSENDMAILCOMMAND_H
#define PANEROSENDMAILCOMMAND_H

#include <QList>
#include <QString>
#include <QStringList>

/**
 * The mail programs Send by E-mail… hands files to, and their commands
 * (FM-10). Panero starts the mail program itself instead of xdg-email:
 * - xdg-email starts it through GIO and ends at once, so a mail program that
 *   breaks off at its start (Evolution on some graphics drivers) left
 *   "nothing happens", without a word (owner's test of 0.11.0~dev.1);
 * - xdg-email cannot attach files for a Flatpak Thunderbird (it calls
 *   "flatpak -compose …"), and the Flatpak sees only some folders: its files
 *   go through the desktop's document portal (PaneroSendMail).
 * Each known program gets its own way of attaching:
 * - Thunderbird (Betterbird, Icedove, SeaMonkey): -compose "subject=…,attachment='…'";
 * - Evolution: a mailto: link with attach=;
 * - KMail: --subject … --attach …;
 * - Claws Mail and Sylpheed: --compose … --attach ….
 */
namespace PaneroSendMailCommand
{
enum class Kind { None, Thunderbird, Evolution, KMail, Claws, Mapi /* Windows (PaneroMapi) */ };

struct Mailer {
    Kind kind = Kind::None;
    QString name;        ///< "Thunderbird"
    QString desktopId;   ///< "org.mozilla.thunderbird.desktop"
    QStringList command; ///< the program and its arguments before Panero's ("flatpak run … org.mozilla.thunderbird")
    QString flatpak;     ///< the Flatpak's id, empty for a program of the system
};

/// The kind of mail program from its desktop entry name and command; None when
/// Panero cannot hand it attachments (a web browser, a web mail).
Kind kindOf(const QString &desktopId, const QString &exec);

/// The mail program of a desktop entry: its command without the field codes
/// (%u, %U …) and without Flatpak's file forwarding (@@u … @@). Kind None when
/// it takes no attachments or the command cannot be read.
Mailer mailer(const QString &name, const QString &desktopId, const QString &exec, const QString &flatpakId);

/// The whole command (program first) that opens a new e-mail with @p subject
/// and @p attachments (paths as the mail program sees them).
QStringList compose(const Mailer &mailer, const QString &subject, const QStringList &attachments);
}

#endif // PANEROSENDMAILCOMMAND_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMAPI_H
#define PANEROMAPI_H

#include <QString>
#include <QStringList>

#include <functional>

/**
 * Files for the mail program of Windows, through Simple MAPI: the way
 * Explorer's Send to › Mail recipient goes. Outlook, Thunderbird, eM Client and
 * others take files this way; web mails and Windows' new Outlook do not all.
 */
namespace PaneroMapi
{
/// The mail program Windows would give files to; empty: none is set up.
QString program();

/// Opens a new e-mail with @p files. The mail program may stay in it until the
/// e-mail is sent, so it runs in a thread of its own. @p failed is called in
/// the GUI thread with the error's number when no e-mail opened (not when the
/// user closes it unsent).
void send(const QString &subject, const QStringList &files, const std::function<void(int)> &failed);
}

#endif // PANEROMAPI_H

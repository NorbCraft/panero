/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCONNECTPOPUP_H
#define PANEROCONNECTPOPUP_H

#include <QUrl>

class QWidget;

/**
 * Connect to Server (D-059 P5): the kind of server as segments (SFTP, FTP, SMB, WebDAV),
 * the address (a full URL also works: "ftps://host/folder"), the recent servers as chips,
 * and the user name and port under "More options". There is no password field: the
 * server's sign-in asks for it when it is needed, so no password is ever remembered here.
 */
namespace PaneroConnectPopup
{
/// The server's URL, or an empty one when cancelled.
QUrl ask(QWidget *parent);
/// A shared folder of the network (Windows): asks for "\\\\server\\folder", signs in to it with
/// Windows' own question when it wants a name and a password, and says what went wrong.
QUrl askShare(QWidget *parent);
/// What an address and the chosen kind make ("host/path" with "sftp" -> sftp://host/path).
QUrl urlFor(const QString &address, const QString &scheme, const QString &user, int port);
}

#endif // PANEROCONNECTPOPUP_H

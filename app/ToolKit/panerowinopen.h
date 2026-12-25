/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROWINOPEN_H
#define PANEROWINOPEN_H

#include <QList>
#include <QString>
#include <QUrl>

class QWidget;

/**
 * Windows: files in other programs. KDE knows the programs by their desktop files, and Windows
 * has none: a file opened the KDE way got an empty "Open With" window there. Windows itself
 * knows them, as in Explorer.
 *
 * On other systems each of these says "not done" (false), and the caller goes on with KDE's way.
 * All of them come back at once; Windows shows its own message when something fails.
 */
namespace PaneroWinOpen
{
/// As a double click in Explorer: a file in its program, a program started, a folder in
/// Explorer. What is not on this computer (a phone, FTP, in an archive) is fetched into a
/// temporary folder first and opens read-only.
bool open(const QUrl &url, QWidget *window);
/// Windows' own "Open with" window, once for each file.
bool openWith(const QList<QUrl> &urls, QWidget *window);
/// Windows' own window for the program that opens every file of this kind.
bool chooseProgram(const QString &path, QWidget *window);
/// Windows' own Properties window.
bool showProperties(const QString &path, QWidget *window);
/// The name of the program that opens @p path, for example "Photos"; empty: none, or not Windows.
QString programFor(const QString &path);
}

#endif // PANEROWINOPEN_H

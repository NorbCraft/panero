/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERONEWFOLDER_H
#define PANERONEWFOLDER_H

#include <QList>
#include <QUrl>

#include <functional>

class QWidget;

/**
 * Makes the folder a copy or a move goes into before the operation starts. KIO takes a
 * destination that is not there as the new name of the (first) item: two files were
 * refused, two folders were mixed up.
 */
namespace PaneroNewFolder
{
/// Makes @p folder and the ones above it that are missing, then calls @p then with those
/// it made, the outermost first (none when the folder was there). Asks nobody and does not
/// block, also on servers and cloud drives. When it cannot be made it says so over @p window
/// and @p then is not called.
void ensure(const QUrl &folder, QWidget *window, const std::function<void(const QList<QUrl> &made)> &then);
}

#endif // PANERONEWFOLDER_H

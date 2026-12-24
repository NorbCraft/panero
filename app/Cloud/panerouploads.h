/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROUPLOADS_H
#define PANEROUPLOADS_H

#include <QString>
#include <QStringList>

class QWidget;

/**
 * Files written to a cloud drive are uploaded in the background. Before Panero
 * quits, a drive is disconnected or its sign-in is removed, the user decides
 * about those that are not uploaded yet.
 */
namespace PaneroUploads
{
enum class Before { Quit, Disconnect, SignOut };
enum class Answer {
    Uploaded, ///< nothing waits any more (or nothing did)
    Anyway,   ///< the user does not want to wait
    Cancelled,
};
/// Asks when files of the connected drives @p ids (PaneroCloud's entries) still wait,
/// and waits for them if the user wants to. Blocks with an event loop.
Answer letFinish(QWidget *parent, const QStringList &ids, Before before);
/// All connected drives.
Answer letFinish(QWidget *parent, Before before);
}

#endif // PANEROUPLOADS_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROOFFLINEPROBLEM_H
#define PANEROOFFLINEPROBLEM_H

#include <QString>

class QWidget;

/**
 * The questions about a folder kept on this device whose synchronisation cannot
 * go on by itself (PaneroOffline::PinStatus::needsAnswer()): many files deleted on
 * one side, the folder gone in the cloud, bisync's lists lost.
 */
namespace PaneroOfflineProblem
{
/// Asks and does what the user chose. Nothing happens for a folder without a problem.
void solve(QWidget *parent, const QString &remote, const QString &pin);
/// The first kept folder of the drive that waits for an answer.
void solveFirst(QWidget *parent, const QString &remote);
}

#endif // PANEROOFFLINEPROBLEM_H

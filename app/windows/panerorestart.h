/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERORESTART_H
#define PANERORESTART_H

#include <QPair>
#include <QString>
#include <QVector>

/**
 * Panero starts again after itself, for a new look or for imported settings.
 * On Linux a line of shell waits until it has ended; on Windows the new
 * process does, at the start of main().
 */
namespace PaneroRestart
{
/// Starts the next Panero, which waits for this one (call it when this one
/// quits). @p stageDir: it puts these files of an import in their places
/// (name in the folder, target) before it reads its settings.
void startNext(const QString &stageDir = QString(), const QVector<QPair<QString, QString>> &files = {});

/// The first thing in main(): waits for the Panero that started this one.
void waitForTheOneBefore();
}

#endif // PANERORESTART_H

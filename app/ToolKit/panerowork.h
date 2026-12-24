/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROWORK_H
#define PANEROWORK_H

#include <QFutureWatcher>
#include <QObject>
#include <QtConcurrent/QtConcurrentRun>

namespace PaneroWork
{
/// Runs @p work on a worker thread and gives its result to @p done in the window's thread,
/// unless @p context is gone by then. What asks a drive that may be slow goes through it (or
/// through PaneroSlowPaths): such a drive must not hold the window (D-018; review 1-25, 3-16).
template<typename Work, typename Done>
void run(QObject *context, Work work, Done done)
{
    using Result = decltype(work());
    auto *watcher = new QFutureWatcher<Result>(context);
    QObject::connect(watcher, &QFutureWatcherBase::finished, context, [watcher, done]() {
        const Result result = watcher->result();
        watcher->deleteLater();
        done(result);
    });
    watcher->setFuture(QtConcurrent::run(work));
}
}

#endif // PANEROWORK_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERORENDERENGINE_H
#define PANERORENDERENGINE_H

#include <QFuture>
#include <QThreadPool>
#include <QtConcurrentRun>

/**
 * CPU work of the viewer and editor (rendering, histograms, export) runs on
 * this pool, so it never queues behind file and cloud I/O on Qt's global
 * pool, and file work never waits for a render. One core is left for the
 * GUI thread. The render pipeline itself moves here in phase V4
 * (dev/REVIEW-2026-12.md section 7.3).
 */
class PaneroRenderEngine
{
public:
    static PaneroRenderEngine &instance();

    QThreadPool *pool() { return &m_pool; }

    template<typename Function>
    auto run(Function function) -> QFuture<decltype(function())>
    {
        return QtConcurrent::run(&m_pool, function);
    }

private:
    PaneroRenderEngine();
    QThreadPool m_pool;
};

#endif // PANERORENDERENGINE_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerorenderengine.h"

#include <QThread>

PaneroRenderEngine &PaneroRenderEngine::instance()
{
    static PaneroRenderEngine engine;
    return engine;
}

PaneroRenderEngine::PaneroRenderEngine()
{
    m_pool.setMaxThreadCount(qMax(1, QThread::idealThreadCount() - 1));
}

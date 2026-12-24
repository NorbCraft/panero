/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromainnotice.h"

#include "ToolKit/panerotoolchrome.h"
#include "GUI/kfnkeys.h"
#include "krglobal.h"
#include "krusaderview.h"

#include <QMainWindow>
#include <QPointer>

PaneroNotice *PaneroMainNotice::get()
{
    static QPointer<PaneroNotice> shared;
    auto *main = qobject_cast<QMainWindow *>(krMainWindow);
    if (!shared && main && main->centralWidget()) {
        shared = new PaneroNotice(main->centralWidget(), main);
        shared->setObjectName(QStringLiteral("paneroMainNotice"));
    }
    if (shared) { // over the lists: not on the panels' status lines and the function keys
        const QWidget *keys = MAIN_VIEW ? MAIN_VIEW->fnKeys() : nullptr;
        shared->setBottomMargin((keys && keys->isVisible() ? keys->height() : 0) + shared->fontMetrics().height() * 2);
    }
    return shared;
}

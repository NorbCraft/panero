/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroonepanel.h"

#include "icon.h"
#include "krglobal.h"
#include "krusaderview.h"

#include <QPointer>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KI18n/KLocalizedString>
#include <KWidgetsAddons/KToggleAction>
#include <KXmlGui/KActionCollection>

namespace
{
QPointer<KToggleAction> s_action;
}

void PaneroOnePanel::setupActions(KActionCollection *collection, QObject *parent)
{
    auto *action = new KToggleAction(Icon(QStringLiteral("view-right-close")), i18n("&One Panel"), parent);
    action->setIconText(i18nc("toolbar button", "One Panel"));
    action->setToolTip(i18n("One panel: show one file list instead of two (Ctrl+Alt+O)"));
    action->setWhatsThis(i18n("Hides the second panel. F5 and F6 then ask for the folder to copy or move to; "
                              "the function-key bar has Copy, Cut and Paste. Quick View shows its preview "
                              "beside the files."));
    action->setChecked(saved());
    collection->addAction(QStringLiteral("panero one panel"), action);
    collection->setDefaultShortcut(action, QKeySequence(Qt::CTRL + Qt::ALT + Qt::Key_O));
    QObject::connect(action, &QAction::triggered, action, [](bool on) {
        if (MAIN_VIEW)
            MAIN_VIEW->setOnePanel(on);
    });
    s_action = action;
}

KToggleAction *PaneroOnePanel::action()
{
    return s_action.data();
}

bool PaneroOnePanel::saved()
{
    return KConfigGroup(krConfig, "Panero").readEntry("One Panel", false);
}

void PaneroOnePanel::apply(bool onePanel)
{
    if (s_action)
        s_action->setChecked(onePanel);
    if (MAIN_VIEW)
        MAIN_VIEW->setOnePanel(onePanel);
    else
        KConfigGroup(krConfig, "Panero").writeEntry("One Panel", onePanel);
}

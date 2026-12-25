/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroviewmodeaction.h"

#include "ToolKit/paneroviewswitch.h"

#include <QAction>
#include <QToolBar>
#include <QToolButton>

#include <KI18n/KLocalizedString>

PaneroViewModeAction::PaneroViewModeAction(QAction *details, QAction *thumbnails, QObject *parent)
    : QWidgetAction(parent), m_details(details), m_thumbnails(thumbnails)
{
    setText(i18n("Details / Thumbnails"));
    setToolTip(i18n("Switch the active panel between the Details and Thumbnails views"));
    connect(this, &QAction::triggered, this, &PaneroViewModeAction::toggle);
}

void PaneroViewModeAction::toggle()
{
    if (!m_details || !m_thumbnails)
        return;
    // the view actions are an exclusive, checkable group that follows the active panel
    (m_details->isChecked() ? m_thumbnails : m_details)->trigger();
}

QWidget *PaneroViewModeAction::createWidget(QWidget *parent)
{
    auto *view = new PaneroViewSwitch(parent);
    view->setToolTip(toolTip());
    const auto fill = [](QToolButton *button, QAction *source) {
        if (!source)
            return;
        button->setIcon(source->icon());
        button->setText(source->iconText());
        button->setToolTip(i18n("%1 (click to switch views)", source->text().remove(QLatin1Char('&'))));
    };
    fill(view->details(), m_details);
    fill(view->thumbnails(), m_thumbnails);

    // follow the toolbar: icon size and text position (icons only by default)
    if (auto *bar = qobject_cast<QToolBar *>(parent)) {
        const auto follow = [view, bar]() {
            for (QToolButton *button : {view->details(), view->thumbnails()}) {
                button->setIconSize(bar->iconSize());
                button->setToolButtonStyle(bar->toolButtonStyle());
            }
            view->makeEqual();
        };
        connect(bar, &QToolBar::iconSizeChanged, view, follow);
        connect(bar, &QToolBar::toolButtonStyleChanged, view, follow);
        follow();
    }

    // the mark follows the active panel
    const auto sync = [this, view]() { view->setThumbnails(m_thumbnails && m_thumbnails->isChecked()); };
    connect(view, &PaneroViewSwitch::clicked, this, [this, sync]() {
        toggle();
        sync();
    });
    for (QAction *source : {m_details.data(), m_thumbnails.data()}) {
        if (source)
            connect(source, &QAction::changed, view, sync);
    }
    sync();
    return view;
}

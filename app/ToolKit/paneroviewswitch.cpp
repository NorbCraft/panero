/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroviewswitch.h"

#include <QHBoxLayout>
#include <QToolButton>

PaneroViewSwitch::PaneroViewSwitch(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("panero_view_mode")); // rounded in the Panero style sheet
    setFrameShape(QFrame::StyledPanel);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);
    const auto half = [this, layout]() {
        auto *button = new QToolButton(this);
        button->setAutoRaise(true);
        button->setCheckable(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        layout->addWidget(button);
        connect(button, &QToolButton::clicked, this, [this]() {
            setThumbnails(m_on); // (the click changed one half: whoever switches says so)
            emit clicked();
        });
        return button;
    };
    m_details = half();
    m_thumbnails = half();
    setThumbnails(false);
}

void PaneroViewSwitch::setThumbnails(bool on)
{
    m_on = on;
    m_details->setChecked(!on);
    m_thumbnails->setChecked(on);
}

void PaneroViewSwitch::makeEqual()
{
    for (QToolButton *button : {m_details, m_thumbnails})
        button->setMinimumSize(0, 0);
    const QSize same = m_details->sizeHint().expandedTo(m_thumbnails->sizeHint());
    for (QToolButton *button : {m_details, m_thumbnails})
        button->setMinimumSize(same);
}

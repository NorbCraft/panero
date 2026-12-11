/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofullscreen.h"

#include <QApplication>
#include <QEvent>
#include <QTimer>
#include <QWidget>

PaneroFullScreen::PaneroFullScreen(QWidget *content, QObject *parent)
    : QObject(parent)
    , m_content(content)
    , m_timer(new QTimer(this))
{
    m_timer->setSingleShot(true);
    m_timer->setInterval(2000);
    connect(m_timer, &QTimer::timeout, this, [this]() {
        bool busy = QApplication::activePopupWidget();
        for (const auto &widget : m_keepShown)
            busy = busy || (widget && widget->underMouse());
        for (const auto &control : m_controls)
            busy = busy || (control && control->underMouse());
        if (busy)
            m_timer->start();
        else
            showControls(false);
    });
    content->installEventFilter(this);
}

void PaneroFullScreen::setControls(const QList<QWidget *> &controls)
{
    m_controls.clear();
    for (QWidget *control : controls)
        m_controls.append(control);
}

void PaneroFullScreen::keepShownOver(QWidget *widget)
{
    m_keepShown.append(widget);
}

void PaneroFullScreen::setActive(bool active)
{
    m_active = active;
    m_content->setMouseTracking(active);
    if (active)
        return;
    m_timer->stop();
    for (const auto &control : m_controls) {
        if (control)
            control->hide();
    }
    m_content->unsetCursor();
    m_shown = true;
}

void PaneroFullScreen::showControls(bool shown)
{
    if (!m_active)
        return;
    m_shown = shown;
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: full screen controls %s", shown ? "shown" : "hidden");
    for (const auto &control : m_controls) {
        if (control)
            control->setVisible(shown);
    }
    if (shown) {
        m_content->unsetCursor();
        m_timer->start();
    } else {
        m_content->setCursor(Qt::BlankCursor);
    }
    Q_EMIT controlsShownChanged(shown);
}

bool PaneroFullScreen::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_content && m_active && event->type() == QEvent::MouseMove) {
        if (m_shown)
            m_timer->start();
        else
            showControls(true);
    }
    return QObject::eventFilter(watched, event);
}

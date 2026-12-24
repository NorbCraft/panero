/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMAXIMIZED_H
#define PANEROMAXIMIZED_H

#include <QGuiApplication>
#include <QTimer>
#include <QVariant>
#include <QWidget>
#include <QWindow>

/// A window that was closed maximized opens maximized. In an X11 session GNOME Shell drops
/// that wish for about half of the windows when it comes before they are shown (review 5-10):
/// it is asked for again once the window is there, and a window closed before that still
/// counts as maximized.
namespace PaneroMaximized
{
/// Set while the wish has not been followed yet.
constexpr const char *waiting = "paneroMaximizedWaiting";

/// Call it before the window is shown.
inline void ask(QWidget *window)
{
    window->setWindowState(window->windowState() | Qt::WindowMaximized);
    if (QGuiApplication::platformName() != QLatin1String("xcb"))
        return;
    window->setProperty(waiting, true);
    auto *timer = new QTimer(window);
    timer->setInterval(300);
    int seen = 0;
    QSize size;
    QObject::connect(timer, &QTimer::timeout, window, [window, timer, seen, size]() mutable {
        const QWindow *handle = window->windowHandle();
        if (!handle || !handle->isExposed())
            return; // not there yet
        if (++seen == 1) {
            size = window->size();
            return;
        }
        // there it is, or the user has made another choice meanwhile
        const bool settled = window->isMaximized() || window->isFullScreen() || window->size() != size;
        if (settled)
            window->setProperty(waiting, false);
        if (settled || seen > 4) {
            timer->deleteLater();
            return;
        }
        window->setWindowState(window->windowState() | Qt::WindowMaximized);
    });
    timer->start();
}

inline void show(QWidget *window)
{
    ask(window);
    window->show();
}

/// Whether the window counts as maximized when it is closed.
inline bool is(const QWidget *window)
{
    return window->isMaximized() || window->property(waiting).toBool();
}
}

#endif // PANEROMAXIMIZED_H

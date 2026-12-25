/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerowindowfront.h"

#include <KWindowSystem>

#include <QGuiApplication>
#include <QWidget>
#include <QWindow>

#ifndef Q_OS_WIN
#include <KStartupInfo>
#endif

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

void activateOnWayland(QWindow *window, const QString &token)
{
    if (tracing())
        qInfo("ui: window front %s token=%d", qPrintable(window->title()), int(!token.isEmpty()));
    if (token.isEmpty())
        return; // the desktop refused: it shows that the window is ready, as for any program
    KWindowSystem::setCurrentXdgActivationToken(token);
    KWindowSystem::activateWindow(window);
}
}

// kept by the application object: each tool plugin has its own copy of this file
static const char *const launchProperty = "panero_launch_token";

PaneroWindowFront::Launch::Launch(const QString &token)
{
    qGuiApp->setProperty(launchProperty, token);
}

PaneroWindowFront::Launch::~Launch()
{
    qGuiApp->setProperty(launchProperty, QVariant());
}

QString PaneroWindowFront::launchToken()
{
    return qGuiApp->property(launchProperty).toString();
}

void PaneroWindowFront::bring(QWidget *widget, const QString &given)
{
    if (!widget)
        return;
    const QString token = given.isEmpty() ? launchToken() : given;
    QWidget *window = widget->window();
    const bool wasVisible = window->isVisible();
    if (window->isMinimized())
        window->setWindowState(window->windowState() & ~Qt::WindowMinimized);
    window->show();
    window->raise();
    QWindow *handle = window->windowHandle();
    if (!handle || QGuiApplication::platformName() != QLatin1String("wayland")) {
#ifndef Q_OS_WIN
        if (handle && !token.isEmpty() && QGuiApplication::platformName() == QLatin1String("xcb"))
            KStartupInfo::setNewStartupId(handle, token.toUtf8());
#endif
        window->activateWindow();
        return;
    }
    if (!token.isEmpty()) {
        activateOnWayland(handle, token);
        return;
    }
    // a new window has the focus from the desktop; one that is open already asks for it
    if (!wasVisible || !QGuiApplication::focusWindow() || QGuiApplication::focusWindow() == handle)
        return;
    withToken(handle, [handle](const QString &got) { activateOnWayland(handle, got); });
}

void PaneroWindowFront::withToken(QObject *context, const std::function<void(const QString &)> &done)
{
    // with the user's last key or click in the window that is active now
    QWindow *from = QGuiApplication::focusWindow();
    if (!from || QGuiApplication::platformName() != QLatin1String("wayland")) {
        done(QString());
        return;
    }
    while (from->transientParent() && (from->flags() & Qt::Popup) == Qt::Popup)
        from = from->transientParent(); // a menu closes: its window asks
    const quint32 serial = KWindowSystem::lastInputSerial(from);
    auto *waiting = new QObject(context); // one answer, or none when the window closes first
    QObject::connect(KWindowSystem::self(), &KWindowSystem::xdgActivationTokenArrived, waiting,
                     [waiting, serial, done](int answered, const QString &given) {
                         if (quint32(answered) != serial)
                             return;
                         const auto answer = done; // (this function ends with its connection)
                         const QString token = given;
                         waiting->deleteLater();
                         QObject::disconnect(KWindowSystem::self(), nullptr, waiting, nullptr);
                         answer(token);
                     });
    KWindowSystem::requestXdgActivationToken(from, serial, QGuiApplication::desktopFileName());
}

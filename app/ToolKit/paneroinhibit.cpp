/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroinhibit.h"

#include <QVariantMap>

#if defined(Q_OS_LINUX) && defined(QT_DBUS_LIB)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#define PANERO_INHIBIT_DBUS
#endif
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace
{
constexpr int TimeoutMs = 5000;
#ifdef PANERO_INHIBIT_DBUS
// the older services: GNOME's session for the log-out, the screen saver for the display
struct Older {
    const char *service, *path, *interface, *release;
};
const Older olderLogout = {"org.gnome.SessionManager", "/org/gnome/SessionManager", "org.gnome.SessionManager", "Uninhibit"};
const Older olderIdle = {"org.freedesktop.ScreenSaver", "/ScreenSaver", "org.freedesktop.ScreenSaver", "UnInhibit"};

QDBusMessage callTo(const Older &older, const char *method)
{
    return QDBusMessage::createMethodCall(QLatin1String(older.service), QLatin1String(older.path), QLatin1String(older.interface), QLatin1String(method));
}
#endif
}

PaneroInhibit::PaneroInhibit(What what, QObject *parent)
    : QObject(parent)
    , m_what(what)
{
}

PaneroInhibit::~PaneroInhibit()
{
    release();
}

void PaneroInhibit::trace(const char *text) const
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: inhibit %s %s", m_what == Idle ? "display" : "logout", text);
}

void PaneroInhibit::hold(const QString &reason)
{
    if (m_held && m_reason == reason)
        return;
    release(); // the reason is new: the desktop shows the one it was given
    m_held = true;
    m_reason = reason;
    ask(++m_generation);
}

void PaneroInhibit::release()
{
    if (!m_held)
        return;
    m_held = false;
    ++m_generation;
#ifdef Q_OS_WIN
    if (m_power) {
        CloseHandle(static_cast<HANDLE>(m_power)); // with what it asked for
        m_power = nullptr;
        trace("released");
    }
#endif
    letGo(m_request, m_cookie);
    m_request.clear();
    m_cookie = 0;
}

void PaneroInhibit::ask(int generation)
{
#ifdef PANERO_INHIBIT_DBUS
    QDBusMessage portal = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"), QStringLiteral("/org/freedesktop/portal/desktop"),
                                                         QStringLiteral("org.freedesktop.portal.Inhibit"), QStringLiteral("Inhibit"));
    QVariantMap options;
    options.insert(QStringLiteral("reason"), m_reason);
    portal << QString() << uint(m_what) << options;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(portal, TimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, generation]() {
        watcher->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        if (reply.isError()) {
            if (generation == m_generation)
                askOlder(generation);
            return;
        }
        trace("portal");
        if (generation == m_generation)
            m_request = reply.value().path();
        else
            letGo(reply.value().path(), 0); // released meanwhile
    });
#elif defined(Q_OS_WIN)
    Q_UNUSED(generation)
    if (m_what != Idle)
        return;
    REASON_CONTEXT reason{};
    reason.Version = POWER_REQUEST_CONTEXT_VERSION;
    reason.Flags = POWER_REQUEST_CONTEXT_SIMPLE_STRING;
    std::wstring text = m_reason.toStdWString();
    reason.Reason.SimpleReasonString = &text[0];
    const HANDLE request = PowerCreateRequest(&reason);
    if (request == INVALID_HANDLE_VALUE || request == nullptr)
        return;
    m_power = request;
    const bool display = PowerSetRequest(request, PowerRequestDisplayRequired);
    trace(display && PowerSetRequest(request, PowerRequestSystemRequired) ? "power" : "none");
#else
    Q_UNUSED(generation)
#endif
}

void PaneroInhibit::askOlder(int generation)
{
#ifdef PANERO_INHIBIT_DBUS
    QDBusMessage call = callTo(m_what == Idle ? olderIdle : olderLogout, "Inhibit");
    if (m_what == Idle)
        call << QStringLiteral("Panero") << m_reason;
    else
        call << QStringLiteral(PANERO_APP_ID) << uint(0) << m_reason << uint(1); // 1: the end of the session
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, TimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, generation]() {
        watcher->deleteLater();
        const QDBusPendingReply<uint> reply = *watcher;
        if (reply.isError()) {
            trace("none");
            return;
        }
        trace("older");
        if (generation == m_generation)
            m_cookie = reply.value();
        else
            letGo(QString(), reply.value());
    });
#else
    Q_UNUSED(generation)
#endif
}

void PaneroInhibit::letGo(const QString &request, uint cookie) const
{
#ifdef PANERO_INHIBIT_DBUS
    if (!request.isEmpty())
        QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"), request,
                                                                              QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Close")));
    if (cookie) {
        const Older &older = m_what == Idle ? olderIdle : olderLogout;
        QDBusConnection::sessionBus().asyncCall(callTo(older, older.release) << cookie);
    }
    if (!request.isEmpty() || cookie)
        trace("released");
#else
    Q_UNUSED(request)
    Q_UNUSED(cookie)
#endif
}

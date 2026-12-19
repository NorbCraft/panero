/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroslideshow.h"

#include <KLocalizedString>

#include <QRandomGenerator>
#include <QVariantMap>
#include <algorithm>

#if defined(Q_OS_LINUX) && defined(QT_DBUS_LIB)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#define PANERO_SLIDESHOW_DBUS
#endif

namespace
{
void trace(const QString &line)
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: slideshow %s", qPrintable(line));
}
}

PaneroSlideshow::PaneroSlideshow(QObject *parent)
    : QObject(parent)
{
    m_timer.setSingleShot(false);
    connect(&m_timer, &QTimer::timeout, this, &PaneroSlideshow::advance);
}

PaneroSlideshow::~PaneroSlideshow()
{
    keepAwake(false);
}

const QVector<int> &PaneroSlideshow::intervals()
{
    static const QVector<int> seconds{3, 5, 10};
    return seconds;
}

void PaneroSlideshow::start(const QStringList &photos, const QString &current)
{
    m_photos = photos;
    makeOrder(current);
    m_running = true;
    m_paused = false;
    startTimer();
    keepAwake(true);
    trace(QStringLiteral("on interval=%1 order=%2 photos=%3").arg(m_interval).arg(m_shuffled ? QStringLiteral("shuffled") : QStringLiteral("shown")).arg(m_order.size()));
    Q_EMIT changed();
}

void PaneroSlideshow::stop()
{
    if (!m_running)
        return;
    m_running = false;
    m_paused = false;
    m_onVideo = false;
    m_timer.stop();
    m_photos.clear();
    m_order.clear();
    keepAwake(false);
    trace(QStringLiteral("off"));
    Q_EMIT changed();
}

void PaneroSlideshow::setPaused(bool paused)
{
    if (!m_running || paused == m_paused)
        return;
    m_paused = paused;
    startTimer();
    trace(paused ? QStringLiteral("paused") : QStringLiteral("playing"));
    Q_EMIT changed();
}

void PaneroSlideshow::setInterval(int seconds)
{
    if (!intervals().contains(seconds) || seconds == m_interval)
        return;
    m_interval = seconds;
    if (!m_onVideo)
        startTimer();
    trace(QStringLiteral("interval %1").arg(seconds));
    Q_EMIT changed();
}

void PaneroSlideshow::setShuffled(bool shuffled, const QString &current)
{
    if (shuffled == m_shuffled)
        return;
    m_shuffled = shuffled;
    if (m_running)
        makeOrder(current);
    trace(QStringLiteral("order %1").arg(shuffled ? QStringLiteral("shuffled") : QStringLiteral("shown")));
    Q_EMIT changed();
}

QString PaneroSlideshow::step(const QString &current, int direction, const QStringList &available) const
{
    const int count = m_order.size();
    if (count == 0)
        return QString();
    const int at = m_order.indexOf(current);
    // not in the show (a photo chosen in the strip): from the show's start
    int index = at < 0 ? (direction > 0 ? count - 1 : 0) : at;
    for (int tried = 0; tried < count; ++tried) {
        index = ((index + direction) % count + count) % count;
        if (available.contains(m_order.at(index)))
            return m_order.at(index);
    }
    return QString();
}

void PaneroSlideshow::restartTimer()
{
    startTimer();
}

void PaneroSlideshow::startTimer()
{
    if (!m_running || m_paused)
        m_timer.stop();
    else if (!m_onVideo)
        m_timer.start(m_interval * 1000);
    else if (m_videoLength == VideoLength::First10)
        m_timer.start(10 * 1000);
    else
        m_timer.stop(); // to its end: videoEnded()
}

void PaneroSlideshow::setVideoLength(VideoLength length)
{
    if (length == m_videoLength)
        return;
    m_videoLength = length;
    if (m_onVideo)
        startTimer();
    trace(length == VideoLength::Whole ? QStringLiteral("videos whole") : QStringLiteral("videos first 10 s"));
    Q_EMIT changed();
}

void PaneroSlideshow::setOnVideo(bool video)
{
    if (!m_running || video == m_onVideo)
        return;
    m_onVideo = video;
    startTimer();
}

void PaneroSlideshow::videoEnded()
{
    if (m_running && !m_paused && m_onVideo) {
        trace(QStringLiteral("video ended"));
        Q_EMIT advance();
    }
}

void PaneroSlideshow::makeOrder(const QString &current)
{
    // as shown: from the photo shown on, round to it again
    const int start = qMax(0, m_photos.indexOf(current));
    m_order = m_photos.mid(start) + m_photos.mid(0, start);
    if (m_shuffled && m_order.size() > 2) {
        // the photo shown stays first; the others in a random order
        std::shuffle(m_order.begin() + 1, m_order.end(), *QRandomGenerator::global());
    }
}

void PaneroSlideshow::keepAwake(bool awake)
{
#ifdef PANERO_SLIDESHOW_DBUS
    if (!awake) {
        // an answer still on its way is released when it arrives
        ++m_awakeGeneration;
        release(m_portalRequest, m_cookie);
        m_portalRequest.clear();
        m_cookie = 0;
        return;
    }
    if (!m_portalRequest.isEmpty() || m_cookie)
        return;
    const int generation = ++m_awakeGeneration;
    // the portal first (GNOME, KDE, Flatpak): flag 8 is "idle"
    QDBusMessage portal = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"), QStringLiteral("/org/freedesktop/portal/desktop"),
                                                         QStringLiteral("org.freedesktop.portal.Inhibit"), QStringLiteral("Inhibit"));
    QVariantMap options;
    options.insert(QStringLiteral("reason"), i18n("A slideshow is running"));
    portal << QString() << uint(8) << options;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(portal, 5000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, generation]() {
        watcher->deleteLater();
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        if (!reply.isError()) {
            trace(QStringLiteral("awake portal"));
            if (generation != m_awakeGeneration)
                release(reply.value().path(), 0); // stopped meanwhile
            else
                m_portalRequest = reply.value().path();
            return;
        }
        // org.freedesktop.ScreenSaver (older desktops)
        QDBusMessage saver = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("/ScreenSaver"),
                                                           QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("Inhibit"));
        saver << QStringLiteral("Panero") << i18n("A slideshow is running");
        auto *second = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(saver, 5000), this);
        connect(second, &QDBusPendingCallWatcher::finished, this, [this, second, generation]() {
            second->deleteLater();
            QDBusPendingReply<uint> cookie = *second;
            if (cookie.isError()) {
                trace(QStringLiteral("awake none"));
                return;
            }
            trace(QStringLiteral("awake screensaver"));
            if (generation != m_awakeGeneration)
                release(QString(), cookie.value());
            else
                m_cookie = cookie.value();
        });
    });
#else
    Q_UNUSED(awake)
#endif
}

void PaneroSlideshow::release(const QString &portalRequest, uint cookie)
{
#ifdef PANERO_SLIDESHOW_DBUS
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!portalRequest.isEmpty()) {
        bus.asyncCall(QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"), portalRequest,
                                                     QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Close")));
        trace(QStringLiteral("awake released"));
    }
    if (cookie) {
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("/ScreenSaver"),
                                                           QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("UnInhibit"));
        call << cookie;
        bus.asyncCall(call);
        trace(QStringLiteral("awake released"));
    }
#else
    Q_UNUSED(portalRequest)
    Q_UNUSED(cookie)
#endif
}

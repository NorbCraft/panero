/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroslideshow.h"

#include <KLocalizedString>

#include <QRandomGenerator>
#include <algorithm>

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
    , m_awake(new PaneroInhibit(PaneroInhibit::Idle, this))
{
    m_timer.setSingleShot(false);
    connect(&m_timer, &QTimer::timeout, this, &PaneroSlideshow::advance);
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
    m_reading = false;
    startTimer();
    m_awake->hold(i18n("A slideshow is running"));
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
    m_awake->release();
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
    else if (m_reading)
        m_timer.start(ReadingLimit * 1000);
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
    if (!m_running || (video == m_onVideo && !m_reading))
        return;
    m_onVideo = video;
    m_reading = false;
    startTimer();
}

void PaneroSlideshow::photoAsked()
{
    if (!m_running)
        return;
    m_onVideo = false;
    m_reading = true;
    startTimer();
}

void PaneroSlideshow::photoShown()
{
    if (!m_running || !m_reading)
        return;
    m_reading = false;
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

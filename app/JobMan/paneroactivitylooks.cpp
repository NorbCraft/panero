/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroactivitylooks.h"
#include "../krglobal.h"
#include "paneroactivity.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QStringList>

namespace
{
char s_look = 0;

char lookOf(const QString &key)
{
    if (key == QLatin1String("ring"))
        return 'b';
    if (key == QLatin1String("card"))
        return 'd';
    return 'c'; // "progress", the default
}
}

namespace PaneroActivityLooks
{
QString configKey()
{
    return QStringLiteral("Activity Button");
}

QStringList keys()
{
    return {QStringLiteral("ring"), QStringLiteral("progress"), QStringLiteral("card")};
}

char buttonLook()
{
    if (!s_look)
        reload();
    return s_look;
}

void reload()
{
    s_look = lookOf(KConfigGroup(krConfig, "Panero Appearance").readEntry(configKey(), QStringLiteral("progress")));
}

qint64 RateMeter::secondsLeft(qint64 done, qint64 total, bool paused)
{
    if (!m_clock.isValid())
        m_clock.start();
    const qint64 now = m_clock.elapsed();
    if (paused || total <= 0 || (!m_samples.isEmpty() && done < m_samples.last().second))
        m_samples.clear();
    else if (m_samples.isEmpty() || now - m_samples.last().first >= 200)
        m_samples.append(qMakePair(now, done));
    while (m_samples.size() > 2 && now - m_samples.first().first > 5000)
        m_samples.removeFirst();
    if (m_samples.size() >= 2 && m_samples.last().first - m_samples.first().first >= 1000) {
        const double seconds = (m_samples.last().first - m_samples.first().first) / 1000.0;
        const double speed = double(m_samples.last().second - m_samples.first().second) / seconds;
        if (speed > 0)
            return qint64(double(total - done) / speed);
    }
    return -1;
}

Summary summarize()
{
    Summary s;
    int percentSum = 0;
    for (const PaneroActivityTransfer &t : PaneroActivity::self()->transfers()) {
        if (t.source != QLatin1String("files") || t.queued)
            continue;
        if (++s.running == 1)
            s.what = t.name;
        s.paused = s.paused || t.paused;
        percentSum += qMax(0, t.percent);
        if (t.total > 0 && t.done >= 0) {
            s.done += t.done;
            s.total += t.total;
        }
    }
    if (s.running > 1)
        s.what = i18np("1 file operation", "%1 file operations", s.running);
    if (s.total > 0)
        s.percent = int(s.done * 100 / s.total);
    else if (s.running > 0)
        s.percent = percentSum / s.running;
    s.percent = qBound(0, s.percent, 100);
    return s;
}
}

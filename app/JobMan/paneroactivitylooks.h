/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROACTIVITYLOOKS_H
#define PANEROACTIVITYLOOKS_H

#include <QElapsedTimer>
#include <QPair>
#include <QString>
#include <QVector>

#include <functional>

struct PaneroActivityTransfer;

/**
 * The Activity button's look while files are copied, moved, packed or deleted
 * (the owner's choice on 0.6.0~dev.4: B, C and D in Settings › Look, C by
 * default). When nothing runs every look is the round button with its ring.
 *   Ring     ("ring", b): the ring as large as the button, the percentage inside;
 *   Progress ("progress", c, the default): the button widens: the ring, "54 %"
 *            and the time left;
 *   Card     ("card", d): the button widens to a small card: what runs, a slim
 *            bar, the percentage and the time left.
 * The setting is "Activity Button" in [Panero Appearance].
 */
namespace PaneroActivityLooks
{
/// 'b', 'c' or 'd' (above)
char buttonLook();
/// Reads the setting again (Settings › Look was applied).
void reload();
/// The setting's values, in the order Settings lists them.
QStringList keys();
QString configKey();

/// The time left from the bytes done over the last few seconds (KIO reports no
/// speed for a copy of many small files).
class RateMeter
{
public:
    /// -1: not known yet
    qint64 secondsLeft(qint64 done, qint64 total, bool paused);
    void reset() { m_samples.clear(); }

private:
    QElapsedTimer m_clock;
    QVector<QPair<qint64, qint64>> m_samples; ///< (ms, bytes done)
};

/// What the file operations do now, together.
struct Summary {
    int running = 0;
    QString what;      ///< the one operation's title, or "2 file operations"
    qint64 done = 0;   ///< bytes, of those that know them
    qint64 total = 0;
    int percent = 0;
    bool paused = false;
};
Summary summarize();
}

#endif // PANEROACTIVITYLOOKS_H

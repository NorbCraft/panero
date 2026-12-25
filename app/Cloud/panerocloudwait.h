/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCLOUDWAIT_H
#define PANEROCLOUDWAIT_H

#include <QProgressDialog>

#include <functional>

/**
 * A small window over Panero while something of a cloud drive must end first
 * (an upload, a synchronisation): the event loop goes on, Panero's windows take
 * no input, and Cancel ends the waiting.
 */
class PaneroCloudWait
{
public:
    /// @p name: the window's object name (window tests).
    PaneroCloudWait(QWidget *parent, const QString &text, const QString &name);
    void setText(const QString &text);
    /// Waits until @p over says so (asked ten times a second); false: cancelled.
    bool until(const std::function<bool()> &over);
    bool isCancelled() const { return m_cancelled; }

    /// Runs @p work in a worker and waits for it; nothing to cancel. The window
    /// comes only when it takes longer than a moment.
    static void inWorker(QWidget *parent, const QString &text, const std::function<void()> &work);

private:
    QProgressDialog m_window;
    bool m_cancelled = false;
};

#endif // PANEROCLOUDWAIT_H

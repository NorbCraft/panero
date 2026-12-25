/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPIPE_H
#define PANEROPIPE_H

#include <QString>
#include <QVariant>

#include <functional>

class PaneroPipeEnd;

/**
 * Windows has no session bus. There, one process of the user answers for a name ("window": a
 * main window of Panero, "tools": Photos, PDF, Player and Text), and other starts of Panero
 * ask it over a named pipe.
 *
 * - A mutex says whose the name is, so of two starts at the same moment one gets it. Windows
 *   gives it back when its process ends, after a crash too.
 * - join() waits in line: a connection to the one that answers stays open, and when it breaks,
 *   the next one takes the name.
 * - The pipe belongs to the user: its name is made from the user, the desktop session, the
 *   settings folder and whether Panero runs as administrator; only this user may open it, and
 *   call() speaks only to a process of the same user.
 * - Calls arrive in a thread of the pipe's own, so a busy window does not hold up the answer.
 *
 * An object lives until the process ends.
 */
class PaneroPipe
{
public:
    /// Sends the answer; from any thread, once.
    using Reply = std::function<void(const QVariant &)>;
    /// Runs in the pipe's thread.
    using Handler = std::function<void(const QString &method, const QVariantList &arguments, const Reply &reply)>;

    PaneroPipe(const QString &name, const Handler &handler);
    PaneroPipe(const PaneroPipe &) = delete;
    PaneroPipe &operator=(const PaneroPipe &) = delete;

    /// Takes the name. False: another process has it.
    bool claim();
    /// The same, and waits in line when another process has it.
    bool join();
    /// Gives the name back; nothing is answered from now on.
    void leave();

    /// Asks the process that has @p name; waits at most @p timeout ms. @p answered is false when
    /// there is none, or it did not answer in time. The window it opens may come to the front.
    static QVariant call(const QString &name, const QString &method, const QVariantList &arguments, int timeout, bool *answered = nullptr);

private:
    PaneroPipeEnd *m_end;
};

#endif // PANEROPIPE_H

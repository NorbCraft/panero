/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROADMINJOB_H
#define PANEROADMINJOB_H

#include "../windows/paneroadminfiles.h"

#include <QList>
#include <QUrl>

#include <KIO/Job>

#include <memory>

/**
 * File operations that only an administrator may do, on Windows (D-077 W12): the job runs
 * PaneroAdminFiles in a thread of its own, and Windows asks "Do you want to allow…". A No ends
 * it as if the user had stopped it. Undo asks in the same way.
 *
 * Whoever starts a job of KIO's asks here first. On other systems the answer is always null.
 */
class PaneroAdminJob : public KIO::Job
{
    Q_OBJECT
public:
    using Step = PaneroAdminFiles::Step;

    /// The running job for @p steps, or null: the user's own rights will do. @p undoText names
    /// it in the menu ("Und&o: Move"); empty: it is not for Undo.
    static KIO::Job *startIfNeeded(const QVector<Step> &steps, const QString &undoText, bool replace = false);
    /// The steps of KIO::copy() and KIO::move(), or with @p newName of copyAs() and moveAs().
    /// None when an item or @p destination is not on this computer.
    static QVector<Step> copySteps(const QList<QUrl> &urls, const QUrl &destination, bool move, bool newName);
    /// The same for the Recycle Bin and for deleting.
    static QVector<Step> removeSteps(const QList<QUrl> &urls, bool trash);

#ifdef Q_OS_WIN
    ~PaneroAdminJob() override;

protected:
    bool doKill() override;
    bool doSuspend() override { return false; }

private:
    PaneroAdminJob(const QVector<Step> &steps, const QString &undoText, bool replace);
    void startWork();
    void ended(const PaneroAdminFiles::Result &result);
    static void record(const QVector<Step> &back, const QVector<Step> &steps, const QString &undoText);
    static void undo(QVector<Step> back, const QVector<Step> &steps, const QString &undoText);

    const QVector<Step> m_steps;
    const QString m_undoText;
    const bool m_replace;
    std::shared_ptr<PaneroAdminFiles::Progress> m_progress;
    class QTimer *m_timer = nullptr;
#endif
};

#endif // PANEROADMINJOB_H

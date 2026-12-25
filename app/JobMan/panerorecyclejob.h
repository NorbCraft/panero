/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERORECYCLEJOB_H
#define PANERORECYCLEJOB_H

#include "../ToolKit/panerorecyclebin.h"

#include <QList>
#include <QUrl>

#include <KIO/Job>

#include <memory>

/**
 * Moves local files to the Windows Recycle Bin in a worker thread (IFileOperation can take
 * long for big folders, and never in the GUI thread). Reports files done / total. Killing it
 * stops after the item being moved. When the thread ends, the moved items are recorded for
 * Undo (PaneroUndo) - also after a kill.
 */
class PaneroRecycleJob : public KIO::Job
{
    Q_OBJECT
public:
    explicit PaneroRecycleJob(const QList<QUrl> &urls);
    ~PaneroRecycleJob() override;

protected:
    bool doKill() override;
    bool doSuspend() override { return false; }

private:
    void startWork();
    void poll();
    struct State;
    QList<QUrl> m_urls;
    std::shared_ptr<State> m_state;
    class QTimer *m_timer = nullptr;
};

#endif // PANERORECYCLEJOB_H

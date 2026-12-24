/*
    SPDX-FileCopyrightText: 2003 Csaba Karai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef SYNCHRONIZEDIALOG_H
#define SYNCHRONIZEDIALOG_H

// QtWidgets
#include <QDialog>

#include "synchronizer.h"

class QCheckBox;
class QLabel;
class QProgressBar;
class QPushButton;

/// "Start" and the progress of Synchronize Folders. exec() returns when the run has ended;
/// result() says how.
class SynchronizeDialog : public QDialog
{
    Q_OBJECT

public:
    enum Result {
        NotStarted = QDialog::Rejected,
        Complete, ///< everything was done
        Incomplete, ///< something was left out, or the run was stopped (the user was told)
        CompareAgain ///< the same, and the user wants to see what is left
    };

    /// what the list shows: copies to the left and to the right, deletions on the left
    struct Todo {
        int leftNr = 0, rightNr = 0, deleteNr = 0;
        KIO::filesize_t leftSize = 0, rightSize = 0, deleteSize = 0;
    };

    SynchronizeDialog(QWidget *parent, Synchronizer *synchronizer, const Todo &todo, int parallel);
    ~SynchronizeDialog() override;

public slots:
    void reject() override; ///< Close, or Stop while it runs

private:
    void start();
    void showProgress();
    void pauseOrResume();
    void finished();
    /// what was not done and why; true: compare again
    bool tellNotDone();

    QCheckBox *addPart(const QString &text, int count, QLabel **ready);

    Synchronizer *m_synchronizer;
    SynchronizeRun *m_run = nullptr;
    Todo m_todo;
    const int m_parallel;
    const bool m_trash;
    bool m_isPaused = false;

    QCheckBox *m_toLeft, *m_toRight, *m_remove, *m_ask;
    QLabel *m_leftReady, *m_rightReady, *m_removeReady;
    QProgressBar *m_progress;
    QPushButton *m_start, *m_pause, *m_close;
};

#endif

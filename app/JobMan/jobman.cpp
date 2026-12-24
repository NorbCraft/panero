/*
    SPDX-FileCopyrightText: 2016-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "jobman.h"
#include "paneroopjournal.h"

// QtCore
#include <QDebug>
#include <QTimer>
#include <QUrl>
// QtWidgets
#include <QComboBox>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>
#include <KIO/Global>
#include <KIOWidgets/KIO/FileUndoManager>
#include <kio_version.h>

#include "krjob.h"
#include "paneroactivity.h"
#include "paneroactivitywindow.h"
#include "panerocloudbutton.h"
#include "panerojobwindow.h"
#include "paneroundo.h"
#include "../Dialogs/paneropopup.h"
#include "../krglobal.h"
#include "../icon.h"

#include <QEvent>
#include <QEventLoop>
#include <QToolButton>

namespace {
bool isTransfer(const KrJob *job)
{
    return job->type() == KrJob::Copy || job->type() == KrJob::Move;
}

}




JobMan::JobMan(QObject *parent) : QObject(parent)
{
    // job control action
    m_controlAction = new KToolBarPopupAction(Icon("media-playback-pause"),
                                          i18n("Play/Pause &Job"), this);
    m_controlAction->setEnabled(false);
    connect(m_controlAction, &QAction::triggered, this, &JobMan::slotControlActionTriggered);

    // Panero (D-048): the Activity (flyout and window) shows the jobs, the cloud transfers and
    // the history; the job toolbar's button opens it too
    auto *menu = new QMenu(krMainWindow);
    menu->addAction(Icon("view-list-details"), i18n("Show Activity"), this, []() { PaneroActivityView::showWindow(krMainWindow); });
    m_controlAction->setMenu(menu);
    m_jobsAction = new PaneroJobsAction(this);
    m_cloudAction = new PaneroCloudAction(this);
    m_pauseAllAction = new QAction(Icon("media-playback-pause"), i18n("Pause All Jobs"), this);
    m_pauseAllAction->setVisible(false);
    connect(m_pauseAllAction, &QAction::triggered, this, &JobMan::slotControlActionTriggered);

    // progress bar action
    m_progressBar = new QProgressBar();
    m_progressBar->setToolTip(i18n("No operations running")); // Panero: translated at runtime (WD-8)
    m_progressBar->setEnabled(false);
    // listen to clicks on progress bar
    m_progressBar->installEventFilter(this);

    auto *progressAction = new QWidgetAction(krMainWindow);
    progressAction->setText(i18n("Job Progress Bar"));
    progressAction->setDefaultWidget(m_progressBar);
    m_progressAction = progressAction;

    // job queue mode action
    KConfigGroup cfg(krConfig, "JobManager");
    m_queueMode = cfg.readEntry("Queue Mode", false);
    m_modeAction = new QAction(Icon("media-playlist-repeat"), i18n("Run Copy and Move One at a Time"),
                              krMainWindow);
    m_modeAction->setToolTip(i18n("Wait for the running operation before starting the next one"));
    m_modeAction->setCheckable(true);
    m_modeAction->setChecked(m_queueMode);
    connect(m_modeAction, &QAction::toggled, this, [=](bool checked) mutable {
        m_queueMode = checked;
        cfg.writeEntry("Queue Mode", m_queueMode);
    });

    // undo action
    KIO::FileUndoManager *undoManager = KIO::FileUndoManager::self();
    undoManager->uiInterface()->setParentWidget(krMainWindow);

    // Panero: Ctrl+Z, "Undo: Move" (also moves to the Windows Recycle Bin, PaneroUndo)
    PaneroUndo *undo = PaneroUndo::self();
    m_undoAction = new QAction(Icon("edit-undo"), undo->undoText(), krMainWindow);
    m_undoAction->setEnabled(undo->isUndoAvailable());
    connect(m_undoAction, &QAction::triggered, undo, &PaneroUndo::undo);
    connect(undo, &PaneroUndo::undoAvailable, m_undoAction, &QAction::setEnabled);
    connect(undo, &PaneroUndo::undoTextChanged, this, &JobMan::slotUndoTextChange);
    slotUndoTextChange(undo->undoText());
    PaneroActivityView::setJobActions(m_undoAction, m_modeAction, m_pauseAllAction);
}

QAction *JobMan::jobsAction() const
{
    return m_jobsAction;
}

QAction *JobMan::cloudAction() const
{
    return m_cloudAction;
}

bool JobMan::waitForJobs(bool waitForUserInput)
{
    // the file operations, and what a tool writes: Combine, a clip, Paste Edit (review 3-14)
    PaneroActivity *activity = PaneroActivity::self();
    if (m_jobs.isEmpty() && activity->writing().isEmpty() && !waitForUserInput)
        return true;

    // Panero's pop-up (it was a system message box): what still runs, by name
    QStringList running;
    for (KrJob *job : qAsConst(m_jobs))
        running << PaneroJobWindow::summary(job);
    const QList<PaneroActivityTransfer> tools = activity->writing();
    for (const PaneroActivityTransfer &tool : tools)
        running << tool.name;
    const int count = running.size();
    PaneroPopup popup(krMainWindow, PaneroPopup::Warning,
                      count ? i18np("One operation is not finished. Quit Panero?", "%1 operations are not finished. Quit Panero?", count)
                            : i18n("Quit Panero?"),
                      count ? i18np("Quitting stops it. What is done so far stays.", "Quitting stops them. What is done so far stays.", count)
                            : QString());
    popup.setObjectName(QStringLiteral("paneroQuitQuestion"));
    popup.setItems(running);
    popup.addButton(i18n("Cancel"), QIcon(), 1, PaneroPopup::Cancel);
    popup.addButton(count ? i18n("Stop and &Quit") : i18n("&Quit"), Icon("application-exit"), 2, PaneroPopup::Primary);
    if (count)
        popup.setDefaultResult(1);
    if (!waitForUserInput) { // nothing left to ask about: Panero quits
        const auto look = [this, activity, &popup]() {
            if (m_jobs.isEmpty() && activity->writing().isEmpty())
                popup.done(2);
        };
        connect(this, &JobMan::allJobsEnded, &popup, look);
        connect(activity, &PaneroActivity::changed, &popup, look);
    }
    if (popup.run() != 2)
        return false;

    // Every operation, over a copy of the list: each one that ends takes itself off it, and
    // that skipped every second one. The next one in the queue does not start (review 1-15).
    m_stoppingAll = true;
    const QList<KrJob *> jobs = m_jobs;
    for (KrJob *job : jobs) {
        if (m_jobs.contains(job))
            job->cancel();
    }
    m_stoppingAll = false;

    // a tool ends its step and takes its unfinished file away; what cannot be stopped (a
    // photo or a document being written) is waited for
    const QList<PaneroActivityTransfer> rest = activity->writing();
    for (const PaneroActivityTransfer &tool : rest) {
        if (tool.cancel)
            tool.cancel();
    }
    if (!rest.isEmpty()) {
        QEventLoop loop;
        connect(activity, &PaneroActivity::changed, &loop, [activity, &loop]() {
            if (activity->writing().isEmpty())
                loop.quit();
        });
        QTimer::singleShot(30000, &loop, &QEventLoop::quit);
        if (!activity->writing().isEmpty())
            loop.exec(QEventLoop::ExcludeUserInputEvents);
    }
    return true;
}

void JobMan::manageJob(KrJob *job, StartMode startMode)
{
    qDebug() << "new job, startMode=" << startMode;
    managePrivate(job);

    connect(job, &KrJob::started, this, &JobMan::slotKJobStarted);

    const bool enqueue = startMode == Enqueue || (startMode == Default && m_queueMode);
    if (startMode == Start || (startMode == Default && !m_queueMode) ||
        (enqueue && !jobsAreRunning())) {
        job->start();
    }

    updateUI();
    if (isTransfer(job))
        QTimer::singleShot(0, m_jobsAction, &PaneroJobsAction::popupForNewJob);
}

void JobMan::manageStartedJob(KrJob *krJob, KJob *kJob)
{
    managePrivate(krJob, kJob);
    slotKJobStarted(kJob);
    updateUI();
    if (isTransfer(krJob))
        QTimer::singleShot(0, m_jobsAction, &PaneroJobsAction::popupForNewJob);
}

// #### protected slots

void JobMan::slotKJobStarted(KJob *job)
{
    // KJob has two percent() functions
    connect(job, SIGNAL(percent(KJob*,ulong)), this,
            SLOT(slotPercent(KJob*,ulong)));
    connect(job, &KJob::description, this, &JobMan::slotDescription);
    connect(job, &KJob::suspended, this, &JobMan::updateUI);
    connect(job, &KJob::resumed, this, &JobMan::updateUI);
}

void JobMan::slotControlActionTriggered()
{
    if (m_jobs.isEmpty()) {
        PaneroActivityView::showWindow(krMainWindow);
        return;
    }

    const bool anyRunning = jobsAreRunning();
    if (!anyRunning && m_queueMode) {
        m_jobs.first()->start();
    } else {
        for (KrJob *job : qAsConst(m_jobs)) {
            if (anyRunning)
                job->pause();
            else
                job->start();
        }
    }
}

void JobMan::slotPercent(KJob *, unsigned long)
{
    updateUI();
}

void JobMan::slotDescription(KJob*,const QString &description, const QPair<QString,QString> &field1,
                     const QPair<QString,QString> &field2)
{
    // TODO cache all descriptions
    if (m_jobs.length() > 1)
        return;

    m_progressBar->setToolTip(
        QString("%1\n%2: %3\n%4: %5")
            .arg(description, field1.first, field1.second, field2.first, field2.second));
}

void JobMan::slotTerminated(KrJob *krJob)
{
    qDebug() << "terminated, job description: " << krJob->description();

    m_jobs.removeAll(krJob);
    m_windows.remove(krJob);

    // NOTE: ignoring queue mode here. We assume that if queue mode is turned off, the user created
    // jobs which were not already started with a "queue" option and still wants queue behaviour.
    if (!m_stoppingAll && !m_jobs.isEmpty() && !jobsAreRunning()) {
        foreach (KrJob *job, m_jobs) {
            if (!job->isPaused()) {
                // start next job
                job->start();
                break;
            }
        }
    }

    updateUI();
    slotUpdateControlAction();
    if (m_jobs.isEmpty())
        emit allJobsEnded();
}

void JobMan::slotUpdateControlAction()
{
    m_controlAction->setEnabled(!m_jobs.isEmpty());
    m_pauseAllAction->setVisible(!m_jobs.isEmpty());
}

void JobMan::slotUndoTextChange(const QString &text)
{
    m_undoAction->setText(text);
    m_undoAction->setToolTip(KLocalizedString::removeAcceleratorMarker(text));
}

// #### private

namespace
{
/// The journal's name for a job type; empty: not journaled (Trash, links and tests
/// leave nothing partial behind).
QString journalType(KrJob::Type type)
{
    switch (type) {
    case KrJob::Copy:
        return QStringLiteral("copy");
    case KrJob::Move:
        return QStringLiteral("move");
    case KrJob::Delete:
        return QStringLiteral("delete");
    case KrJob::Pack:
        return QStringLiteral("pack");
    case KrJob::Unpack:
        return QStringLiteral("unpack");
    default:
        return QString();
    }
}

/// Panero (25A, D-057 C1): the operations journal sees the job when it really starts
/// (not while it waits in the queue) and when it ends.
void journal(KrJob *job, KJob *startedJob)
{
    const QString type = journalType(job->type());
    if (type.isEmpty())
        return;
    auto begin = [job, type](KJob *kjob) {
        if (!kjob || job->property("paneroJournalId").isValid())
            return;
        const QString id = PaneroOperationJournal::self()->begin(type, job->sources(), job->destination());
        job->setProperty("paneroJournalId", id);
        QObject::connect(kjob, &KJob::result, job, [job, id](KJob *done) {
            const QString result = done->error() == KJob::KilledJobError ? QStringLiteral("canceled")
                : done->error()                                         ? QStringLiteral("failed")
                                                                        : QStringLiteral("done");
            PaneroOperationJournal::self()->end(id, result);
            job->setProperty("paneroJournalId", QString());
        });
    };
    if (startedJob)
        begin(startedJob);
    else
        QObject::connect(job, &KrJob::started, job, [begin](KIO::Job *kjob) { begin(kjob); });
    // a job that goes away without a result (it should not) still gets its end
    QObject::connect(job, &KrJob::terminated, job, [job]() {
        const QString id = job->property("paneroJournalId").toString();
        if (!id.isEmpty())
            PaneroOperationJournal::self()->end(id, QStringLiteral("ended"));
        job->setProperty("paneroJournalId", QString());
    });
}
} // namespace

void JobMan::managePrivate(KrJob *job, KJob *kJob)
{
    journal(job, kJob);
    // Panero (D-048): the Activity shows it while it runs and keeps it in the history
    PaneroActivity::self()->trackJob(job, [this](KrJob *krJob) { showJobWindow(krJob); });

    // Panero: Krusader's progress window for every job (D-022)
    auto *window = new PaneroJobWindow(job, krMainWindow, isTransfer(job));
    m_windows.insert(job, window);
    connect(window, &PaneroJobWindow::finishedInBackground, this, &PaneroJobWindow::notify);

    slotUpdateControlAction();

    connect(job, &KrJob::terminated, this, &JobMan::slotTerminated);

    m_jobs.append(job);
    emit jobManaged(job);
}

void JobMan::showJobWindow(KrJob *krJob)
{
    const QPointer<PaneroJobWindow> window = m_windows.value(krJob);
    if (window)
        window->showNow();
}

void JobMan::updateUI()
{
    int totalPercent = 0;
    for (KrJob *job: qAsConst(m_jobs)) {
        totalPercent += job->percent();
    }
    const bool hasJobs = !m_jobs.isEmpty();
    m_progressBar->setEnabled(hasJobs);
    if (hasJobs) {
        m_progressBar->setValue(totalPercent / m_jobs.length());
    } else {
        m_progressBar->reset();
    }
    if (!hasJobs)
        m_progressBar->setToolTip(i18n("No operations running"));
    if (m_jobs.length() > 1)
        m_progressBar->setToolTip(i18np("%1 operation", "%1 operations", m_jobs.length()));

    const bool running = jobsAreRunning();
    // Panero: the Activity button with its progress ring
    m_jobsAction->setProgress(hasJobs ? totalPercent / m_jobs.length() : 0, m_jobs.length());
    m_pauseAllAction->setVisible(hasJobs);
    m_pauseAllAction->setText(running ? i18n("Pause All Jobs") : i18n("Resume All Jobs"));
    m_pauseAllAction->setIcon(Icon(running ? "media-playback-pause" : "media-playback-start"));
    m_controlAction->setIcon(Icon(
        !hasJobs ? "edit-clear" : running ? "media-playback-pause" : "media-playback-start"));
    m_controlAction->setToolTip(!hasJobs ? i18n("Clear Job List") : running ?
                                          i18n("Pause All Jobs") :
                                          i18n("Resume Job List"));
}

bool JobMan::jobsAreRunning()
{
    return std::any_of(m_jobs.cbegin(), m_jobs.cend(), [](KrJob *job) {return job->isRunning();});
}

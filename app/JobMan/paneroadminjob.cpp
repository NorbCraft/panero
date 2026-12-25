/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroadminjob.h"

#ifdef Q_OS_WIN
#include "../Dialogs/paneromessage.h"
#include "../ToolKit/panerorecyclebin.h"
#include "../krglobal.h"
#include "paneroundo.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QThread>
#include <QTimer>
#include <QWidget>

#include <KI18n/KLocalizedString>
#include <KIO/JobUiDelegateFactory>
#endif

QVector<PaneroAdminJob::Step> PaneroAdminJob::copySteps(const QList<QUrl> &urls, const QUrl &destination, bool move, bool newName)
{
    QVector<Step> steps;
#ifdef Q_OS_WIN
    // (a share is not asked anything here: a dead one would hold up the window)
    if (!destination.isLocalFile() || !PaneroAdminFiles::isHere(destination.toLocalFile()))
        return steps;
    Step step{};
    step.kind = move ? Step::Move : Step::Copy;
    step.folder = QDir::cleanPath(destination.toLocalFile());
    if (newName || !QFileInfo(step.folder).isDir()) { // the one item gets this name
        step.name = QFileInfo(step.folder).fileName();
        step.folder = QFileInfo(step.folder).absolutePath();
    }
    steps.reserve(urls.size());
    for (const QUrl &url : urls) {
        if (!url.isLocalFile())
            return QVector<Step>();
        step.path = QDir::cleanPath(url.toLocalFile());
        steps << step;
    }
#else
    Q_UNUSED(urls)
    Q_UNUSED(destination)
    Q_UNUSED(move)
    Q_UNUSED(newName)
#endif
    return steps;
}

QVector<PaneroAdminJob::Step> PaneroAdminJob::removeSteps(const QList<QUrl> &urls, bool trash)
{
    QVector<Step> steps;
#ifdef Q_OS_WIN
    steps.reserve(urls.size());
    for (const QUrl &url : urls) {
        if (!url.isLocalFile())
            return QVector<Step>();
        steps << Step{trash ? Step::Trash : Step::Delete, QDir::cleanPath(url.toLocalFile()), QString(), QString()};
    }
#else
    Q_UNUSED(urls)
    Q_UNUSED(trash)
#endif
    return steps;
}

KIO::Job *PaneroAdminJob::startIfNeeded(const QVector<Step> &steps, const QString &undoText, bool replace)
{
#ifdef Q_OS_WIN
    if (!steps.isEmpty() && PaneroAdminFiles::needed(steps))
        return new PaneroAdminJob(steps, undoText, replace);
#else
    Q_UNUSED(steps)
    Q_UNUSED(undoText)
    Q_UNUSED(replace)
#endif
    return nullptr;
}

#ifdef Q_OS_WIN
PaneroAdminJob::PaneroAdminJob(const QVector<Step> &steps, const QString &undoText, bool replace)
    : m_steps(steps), m_undoText(undoText), m_replace(replace), m_progress(std::make_shared<PaneroAdminFiles::Progress>())
{
    setCapabilities(KJob::Killable);
    setUiDelegate(KIO::createDefaultJobUiDelegate()); // errors are shown like those of KIO's jobs
    setTotalAmount(KJob::Files, quint64(steps.size()));
    QTimer::singleShot(0, this, &PaneroAdminJob::startWork);
}

PaneroAdminJob::~PaneroAdminJob()
{
    m_progress->stop = true;
}

bool PaneroAdminJob::doKill()
{
    m_progress->stop = true;
    return true;
}

void PaneroAdminJob::startWork()
{
    const QVector<Step> steps = m_steps;
    const QString undoText = m_undoText;
    const bool replace = m_replace;
    const std::shared_ptr<PaneroAdminFiles::Progress> progress = m_progress;
    const auto result = std::make_shared<PaneroAdminFiles::Result>();
    // the window gets Windows' question; without one it waits in the taskbar
    const quintptr window = krMainWindow ? quintptr(krMainWindow->window()->winId()) : 0;
    QThread *thread = QThread::create([steps, replace, window, progress, result]() {
        *result = PaneroAdminFiles::run(steps, replace, window, progress.get());
    });
    // what was done can be undone, also when the job was stopped meanwhile
    connect(thread, &QThread::finished, qApp, [thread, result, steps, undoText]() {
        if (!undoText.isEmpty() && !result->back.isEmpty())
            record(result->back, steps, undoText);
        thread->deleteLater();
    });
    connect(thread, &QThread::finished, this, [this, result]() { ended(*result); });
    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, [this]() { setPercent(static_cast<unsigned long>(m_progress->percent)); });
    m_timer->start(200);
    emit description(this, i18n("Changing files with administrator rights"),
                     qMakePair(i18nc("The source of a file operation", "Source"), QDir::toNativeSeparators(m_steps.first().path)));
    thread->start();
}

void PaneroAdminJob::ended(const PaneroAdminFiles::Result &result)
{
    m_timer->stop();
    if (result.stopped) {
        setError(KJob::KilledJobError);
    } else if (!result.error.isEmpty()) {
        setError(KIO::ERR_WORKER_DEFINED); // its text is the message
        setErrorText(result.error);
    } else {
        setProcessedAmount(KJob::Files, quint64(m_steps.size()));
        setPercent(100);
    }
    emitResult();
}

void PaneroAdminJob::record(const QVector<Step> &back, const QVector<Step> &steps, const QString &undoText)
{
    PaneroUndo::self()->recordCommand(undoText, [back, steps, undoText]() { undo(back, steps, undoText); });
}

void PaneroAdminJob::undo(QVector<Step> back, const QVector<Step> &steps, const QString &undoText)
{
    QWidget *window = krMainWindow;
    const bool fromBin = steps.first().kind == Step::Trash;
    QList<QUrl> restored;
    for (Step &step : back) {
        const QString place = QDir(step.folder).filePath(step.name);
        if (fromBin) {
            // (Windows does not always say where in the Recycle Bin the item went)
            if (step.path.isEmpty())
                step.path = PaneroRecycleBin::findRecycled(PaneroRecycleBin::Item{place, QString(), QDateTime()});
            restored << QUrl::fromLocalFile(place);
        }
        if (step.path.isEmpty() || !QFileInfo::exists(step.path)) {
            PaneroMessage::error(window, fromBin ? i18n("%1 is no longer in the Recycle Bin.", QDir::toNativeSeparators(place))
                                                 : i18n("“%1” is no longer there. Nothing was undone.", QFileInfo(step.path).fileName()));
            return;
        }
        if (steps.first().kind == Step::NewFolder && !QDir(step.path).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
            PaneroMessage::error(window, i18n("The new folder “%1” is not empty any more. It stays.", QFileInfo(step.path).fileName()));
            return;
        }
    }
    auto *job = new PaneroAdminJob(back, QString(), false);
    connect(job, &KJob::result, qApp, [back, steps, undoText, fromBin, restored](KJob *done) {
        emit PaneroUndo::self()->undone(); // the panels look again
        if (done->error() == KJob::KilledJobError) {
            record(back, steps, undoText); // the answer was No: it can still be undone
        } else if (done->error()) {
            PaneroMessage::error(krMainWindow, i18n("It could not be undone: %1", done->errorString()));
        } else if (fromBin) {
            for (const Step &step : back) // the Recycle Bin's note about an item that is gone from it
                QFile::remove(PaneroRecycleBin::infoPathFor(step.path));
            emit PaneroUndo::self()->stepUndone(QString(), restored);
        } else {
            PaneroUndo::self()->noteUndone(undoText);
        }
    });
}
#endif

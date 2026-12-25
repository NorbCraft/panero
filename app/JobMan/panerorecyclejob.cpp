/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerorecyclejob.h"

#include "../panerowording.h"
#include "paneroundo.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <QTimer>

#include <KI18n/KLocalizedString>
#include <KIO/JobUiDelegateFactory>

struct PaneroRecycleJob::State {
    QMutex mutex;
    bool cancel = false;
    bool finished = false;
    int done = 0;
    QString current;
    QList<PaneroRecycleBin::Item> items;
    QStringList failed;
};

PaneroRecycleJob::PaneroRecycleJob(const QList<QUrl> &urls)
    : m_urls(urls), m_state(std::make_shared<State>())
{
    setCapabilities(KJob::Killable);
    // errors are shown like the ones of KIO's jobs (KrJob shows them on Windows)
    setUiDelegate(KIO::createDefaultJobUiDelegate());
    setTotalAmount(KJob::Files, quint64(urls.size()));
    QTimer::singleShot(0, this, &PaneroRecycleJob::startWork);
}

PaneroRecycleJob::~PaneroRecycleJob()
{
    QMutexLocker lock(&m_state->mutex);
    m_state->cancel = true;
}

bool PaneroRecycleJob::doKill()
{
    QMutexLocker lock(&m_state->mutex);
    m_state->cancel = true;
    return true;
}

void PaneroRecycleJob::startWork()
{
    QStringList paths;
    for (const QUrl &url : qAsConst(m_urls))
        paths << QDir::toNativeSeparators(url.toLocalFile());
    std::shared_ptr<State> state = m_state;
    QThread *thread = QThread::create([state, paths]() {
        for (const QString &path : paths) {
            {
                QMutexLocker lock(&state->mutex);
                if (state->cancel)
                    break;
                state->current = path;
            }
            PaneroRecycleBin::Item item;
            const bool ok = PaneroRecycleBin::moveThere(path, &item);
            QMutexLocker lock(&state->mutex);
            if (ok)
                state->items << item;
            else
                state->failed << path;
            state->done++;
        }
        QMutexLocker lock(&state->mutex);
        state->finished = true;
    });
    // the record for Undo is made when the thread ends, also if the job was killed meanwhile
    connect(thread, &QThread::finished, qApp, [state, thread]() {
        QList<PaneroRecycleBin::Item> items;
        {
            QMutexLocker lock(&state->mutex);
            items = state->items;
        }
        if (!items.isEmpty())
            PaneroUndo::self()->recordRecycled(items);
        thread->deleteLater();
    });
    connect(thread, &QThread::finished, this, [this]() {
        poll();
        QStringList failed;
        {
            QMutexLocker lock(&m_state->mutex);
            failed = m_state->failed;
        }
        if (!failed.isEmpty()) {
            qWarning() << "Panero: could not move to the Recycle Bin:" << failed;
            setError(KIO::ERR_CANNOT_DELETE);
            setErrorText(i18n("These items could not be moved to the Recycle Bin:\n%1", failed.join(QLatin1Char('\n'))));
        }
        emitResult();
    });
    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &PaneroRecycleJob::poll);
    m_timer->start(200);
    emit description(this, PANERO_TEXT(i18n("Moving to the Trash"), i18n("Moving to the Recycle Bin")));
    thread->start();
}

void PaneroRecycleJob::poll()
{
    int done;
    QString current;
    {
        QMutexLocker lock(&m_state->mutex);
        done = m_state->done;
        current = m_state->current;
    }
    setProcessedAmount(KJob::Files, quint64(done));
    if (!m_urls.isEmpty())
        setPercent(static_cast<unsigned long>(done * 100 / m_urls.size()));
    if (!current.isEmpty())
        emit description(this, PANERO_TEXT(i18n("Moving to the Trash"), i18n("Moving to the Recycle Bin")),
                         qMakePair(i18nc("The source of a file operation", "Source"), current));
}

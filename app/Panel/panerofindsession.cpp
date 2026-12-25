/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofindsession.h"

#include "../FileSystem/panerofilefacts.h"
#include "../FileSystem/virtualfilesystem.h"
#include "../JobMan/paneroactivity.h"
#include "../Search/panerodesktopindex.h"

#include <KI18n/KLocalizedString>

#include <QPointer>
#include <QSet>
#include <QtConcurrentRun>

#include <cstdio>

namespace
{
/// The results folders of the panels now open: each panel has its own.
QSet<QString> &namesInUse()
{
    static QSet<QString> names;
    return names;
}
}

PaneroFindSession::PaneroFindSession(QObject *parent)
    : QObject(parent)
{
    const QString base = i18nc("the virtual folder of a panel's search results", "Search Results");
    m_name = base;
    for (int n = 2; namesInUse().contains(m_name); ++n)
        m_name = QStringLiteral("%1 %2").arg(base).arg(n);
    namesInUse().insert(m_name);

    m_drainTimer.setInterval(200);
    connect(&m_drainTimer, &QTimer::timeout, this, &PaneroFindSession::drain);
    m_publishTimer.setSingleShot(true);
    connect(&m_publishTimer, &QTimer::timeout, this, &PaneroFindSession::publish);
}

PaneroFindSession::~PaneroFindSession()
{
    stop(); // the worker ends at its next file; it keeps only shared data
    if (m_watcher)
        PaneroActivity::self()->removeTransfer(m_activityKey);
    namesInUse().remove(m_name);
}

QUrl PaneroFindSession::resultsUrl() const
{
    QUrl url;
    url.setScheme(QStringLiteral("virt"));
    url.setPath(QLatin1Char('/') + m_name);
    return url;
}

bool PaneroFindSession::isResults(const QUrl &url) const
{
    return url.scheme() == QLatin1String("virt") && url.path().remove(QLatin1Char('/')) == m_name;
}

void PaneroFindSession::start(const PaneroSearch::Query &query, const QString &scope)
{
    stop();
    m_scope = scope;
    m_urls.clear();
    m_published = 0;
    m_status = Status();
    m_status.running = true;
    m_publishTimer.stop();
    VirtualFileSystem::setFiles(m_name, QList<QUrl>(), i18n("Search results in %1", scope));

    const int generation = ++m_generation;
    m_stopFlag = std::make_shared<std::atomic<bool>>(false);
    m_shared = std::make_shared<Shared>();
    m_activityKey = QStringLiteral("search:%1:%2").arg(m_name).arg(generation);
    updateActivity();

    m_watcher = new QFutureWatcher<PaneroSearch::Result>(this);
    QFutureWatcher<PaneroSearch::Result> *watcher = m_watcher;
    const QString activityKey = m_activityKey;
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation, activityKey]() {
        watcher->deleteLater();
        if (watcher == m_watcher)
            m_watcher = nullptr;
        PaneroActivity::self()->removeTransfer(activityKey); // also when a newer search replaced it
        if (generation != m_generation)
            return;
        drain();
        const PaneroSearch::Result result = watcher->result();
        m_drainTimer.stop();
        m_status.running = false;
        m_status.stopped = result.stopped;
        m_status.files = result.files;
        m_status.read = result.read;
        m_status.skipped = result.skipped;
        m_status.unreadable = result.unreadable.size();
        publish();
        trace(QStringLiteral("done found=%1 files=%2 read=%3 skipped=%4 unreadable=%5 stopped=%6 capped=%7 index=%8")
                  .arg(m_status.found)
                  .arg(m_status.files)
                  .arg(m_status.read)
                  .arg(m_status.skipped)
                  .arg(m_status.unreadable)
                  .arg(m_status.stopped && !m_status.capped ? 1 : 0)
                  .arg(m_status.capped ? 1 : 0)
                  .arg(m_status.indexUsed ? 1 : 0));
        emit statusChanged();
        emit finished();
    });

    PaneroSearch::Query q = query;
    if (!q.documentText)
        q.documentText = &PaneroFileFacts::documentText;
    // the index finds words, not patterns
    const bool askIndex = q.insideDocuments && !PaneroSearch::words(q.words).isEmpty() && !q.words.contains(QLatin1Char('*'))
        && !q.words.contains(QLatin1Char('?')) && !qEnvironmentVariableIsSet("PANERO_SEARCH_NO_INDEX");
    const std::shared_ptr<std::atomic<bool>> stopFlag = m_stopFlag;
    const std::shared_ptr<Shared> shared = m_shared;
    watcher->setFuture(QtConcurrent::run([q, askIndex, stopFlag, shared]() {
        PaneroSearch::Query run = q;
        if (askIndex) {
            const QStringList covered = PaneroDesktopIndex::coveredFolders(run.roots);
            if (!covered.isEmpty() && !stopFlag->load()) {
                bool ok = false;
                const QSet<QString> documents = PaneroDesktopIndex::documents(covered, PaneroSearch::words(run.words), &ok);
                if (ok) {
                    run.indexed = documents;
                    QMutexLocker lock(&shared->mutex);
                    shared->indexUsed = true;
                }
            }
        }
        return PaneroSearch::run(
            run, stopFlag.get(),
            [shared](const QList<PaneroSearch::Hit> &batch) {
                QMutexLocker lock(&shared->mutex);
                shared->pending += batch;
            },
            [shared](const PaneroSearch::Progress &progress) {
                QMutexLocker lock(&shared->mutex);
                shared->progress = progress;
            });
    }));
    m_drainTimer.start();
    emit statusChanged();
}

void PaneroFindSession::stop()
{
    if (m_stopFlag)
        *m_stopFlag = true;
}

bool PaneroFindSession::isRunning() const
{
    return m_status.running;
}

PaneroFindSession::Status PaneroFindSession::status() const
{
    return m_status;
}

void PaneroFindSession::recount()
{
    if (m_status.running || m_publishTimer.isActive() || m_published != m_urls.size())
        return; // more hits come
    const QList<QUrl> left = VirtualFileSystem::files(m_name);
    if (left.size() == m_urls.size())
        return;
    m_urls = left;
    m_published = m_urls.size();
    m_status.found = m_urls.size();
    m_status.taken = true;
    emit statusChanged();
}

void PaneroFindSession::clear()
{
    stop();
    ++m_generation; // a running search's last hits are not wanted any more
    if (m_watcher) {
        PaneroActivity::self()->removeTransfer(m_activityKey);
        m_watcher = nullptr; // it deletes itself when it ends
    }
    m_drainTimer.stop();
    m_publishTimer.stop();
    m_urls.clear();
    m_published = 0;
    m_status = Status();
    VirtualFileSystem::setFiles(m_name, QList<QUrl>());
}

void PaneroFindSession::drain()
{
    if (!m_shared)
        return;
    QList<PaneroSearch::Hit> batch;
    PaneroSearch::Progress progress;
    bool indexUsed = false;
    {
        QMutexLocker lock(&m_shared->mutex);
        batch.swap(m_shared->pending);
        progress = m_shared->progress;
        indexUsed = m_shared->indexUsed;
    }
    for (const PaneroSearch::Hit &hit : qAsConst(batch)) {
        if (m_urls.size() >= Limit) {
            if (!m_status.capped) {
                m_status.capped = true;
                stop();
            }
            break;
        }
        m_urls << QUrl::fromLocalFile(hit.path);
    }
    m_status.found = m_urls.size();
    m_status.files = progress.files;
    m_status.folders = progress.folders;
    m_status.indexUsed = indexUsed;
    if (m_urls.size() != m_published && !m_publishTimer.isActive()) {
        // the first hits at once; later the panel reads the whole list again, so less often as it grows
        m_publishTimer.start(m_published == 0 ? 0 : qBound(400, int(m_urls.size() / 6), 1500));
    }
    if (m_status.running)
        updateActivity();
    emit statusChanged();
}

void PaneroFindSession::publish()
{
    m_publishTimer.stop();
    VirtualFileSystem::setFiles(m_name, m_urls, i18n("Search results in %1", m_scope));
    m_published = m_urls.size();
    trace(QStringLiteral("published %1").arg(m_published));
    emit resultsChanged();
}

void PaneroFindSession::updateActivity()
{
    PaneroActivityTransfer transfer;
    transfer.key = m_activityKey;
    transfer.name = i18n("Searching %1", m_scope);
    transfer.source = QStringLiteral("files");
    transfer.current = i18np("1 found", "%1 found", m_status.found);
    transfer.percent = -1;
    const QPointer<PaneroFindSession> self(this);
    transfer.cancel = [self]() {
        if (self)
            self->stop();
    };
    PaneroActivity::self()->setTransfer(transfer);
}

void PaneroFindSession::trace(const QString &message) const
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        fprintf(stderr, "ui: search %s\n", qPrintable(message));
        fflush(stderr);
    }
}

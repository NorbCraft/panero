/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFINDSESSION_H
#define PANEROFINDSESSION_H

#include "../Search/panerosearch.h"

#include <QFutureWatcher>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QTimer>
#include <QUrl>

#include <atomic>
#include <memory>

/**
 * One panel's search (FM-2, TOOLS-SPEC §5.2): runs PaneroSearch in a worker and
 * keeps its hits in the panel's own virtual folder ("virt:/Search Results"),
 * which the panel shows as its list (with the Folder column). With "Inside
 * documents" the desktop's index answers for the folders it covers
 * (PaneroDesktopIndex); the other documents are read. Shows an Activity row
 * with Stop while it runs.
 *
 * The search bar (KrSearchBar) owns one session; the bar asks its panel to open
 * and refresh the results.
 */
class PaneroFindSession : public QObject
{
    Q_OBJECT
public:
    /// At most this many hits are kept: then the search stops ("refine the search").
    static const int Limit = 5000;

    struct Status {
        qint64 found = 0;
        qint64 files = 0;   ///< files looked at
        qint64 folders = 0; ///< folders read
        qint64 read = 0;    ///< documents whose text was read
        int skipped = 0;    ///< cloud folders not read
        int unreadable = 0;
        bool running = false;
        bool stopped = false;
        bool capped = false;   ///< stopped at Limit
        bool indexUsed = false; ///< the desktop's index answered for some folders
        bool taken = false;    ///< some hits were moved away or deleted since
    };

    explicit PaneroFindSession(QObject *parent = nullptr);
    ~PaneroFindSession() override;

    /// The virtual folder of this session's results ("virt:/Search Results", "… 2" …).
    QUrl resultsUrl() const;
    /// True when @p url is this session's results folder.
    bool isResults(const QUrl &url) const;

    /// Starts @p query (a running one is stopped); @p scope names it for the
    /// Activity row ("Documents"). The results folder is emptied first.
    void start(const PaneroSearch::Query &query, const QString &scope);
    void stop();
    bool isRunning() const;
    Status status() const;
    /// The results folder was read again: files that are gone (moved to the Trash …) are not
    /// counted any more.
    void recount();
    /// Empties the results folder (the bar closed).
    void clear();

signals:
    /// New hits are in the results folder (at most a few times a second).
    void resultsChanged();
    /// The counts changed (for the status line).
    void statusChanged();
    void finished();

private:
    struct Shared {
        QMutex mutex;
        QList<PaneroSearch::Hit> pending;
        PaneroSearch::Progress progress;
        bool indexUsed = false;
    };

    void drain();
    void publish();
    void updateActivity();
    void trace(const QString &message) const;

    QString m_name; ///< the virtual folder's name
    QString m_scope;
    QList<QUrl> m_urls;
    Status m_status;
    int m_generation = 0;
    int m_published = 0; ///< hits the panel was told about
    QString m_activityKey;
    std::shared_ptr<std::atomic<bool>> m_stopFlag;
    std::shared_ptr<Shared> m_shared;
    QFutureWatcher<PaneroSearch::Result> *m_watcher = nullptr;
    QTimer m_drainTimer;
    QTimer m_publishTimer;
};

#endif // PANEROFINDSESSION_H

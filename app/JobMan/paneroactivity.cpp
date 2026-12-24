/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroactivity.h"

#include "krjob.h"
#include "panerojobwindow.h"
#include "../icon.h"
#include "../panerowording.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSaveFile>
#include <QStandardPaths>

#include <KI18n/KLocalizedString>
#include <KIO/CopyJob>

#include <algorithm>
#include <cstdio>

namespace
{
constexpr int KeepDays = 30;
constexpr int KeepEntries = 500;

const char *const ActionNames[] = {"trashed", "deleted", "copied", "moved", "linked", "renamed",
                                   "compressed", "extracted", "downloaded", "uploaded", "changed", "created"};
constexpr int ActionCount = int(sizeof(ActionNames) / sizeof(ActionNames[0]));

/// "Documents", "Home", "/" or the server's name: the folder as the user knows it.
QString placeName(const QUrl &url)
{
    const QUrl folder = url.adjusted(QUrl::StripTrailingSlash);
    if (folder.isLocalFile() && QDir::cleanPath(folder.toLocalFile()) == QDir::homePath())
        return i18n("Home");
    const QString name = folder.fileName();
    if (!name.isEmpty())
        return name;
    if (!folder.host().isEmpty())
        return folder.host();
    return folder.toDisplayString(QUrl::PreferLocalFile);
}

QString itemName(const QUrl &url)
{
    const QString name = url.adjusted(QUrl::StripTrailingSlash).fileName();
    return name.isEmpty() ? url.toDisplayString(QUrl::PreferLocalFile) : name;
}

QUrl parentOf(const QUrl &url)
{
    return url.adjusted(QUrl::StripTrailingSlash | QUrl::RemoveFilename);
}
} // namespace

PaneroActivity *PaneroActivity::self()
{
    static auto *instance = new PaneroActivity(QCoreApplication::instance());
    return instance;
}

PaneroActivity::PaneroActivity(QObject *parent)
    : QObject(parent)
{
    m_changed.setSingleShot(true);
    m_changed.setInterval(150); // at most a few updates per second
    connect(&m_changed, &QTimer::timeout, this, &PaneroActivity::changed);
    m_save.setSingleShot(true);
    m_save.setInterval(2000);
    connect(&m_save, &QTimer::timeout, this, &PaneroActivity::save);
    if (QCoreApplication::instance())
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, [this]() {
            if (m_save.isActive())
                save();
        });
    load();
}

void PaneroActivity::scheduleChanged()
{
    if (!m_changed.isActive())
        m_changed.start();
}

// ---- sources ------------------------------------------------------------------

QList<PaneroActivitySource> PaneroActivity::sources() const
{
    QList<PaneroActivitySource> list{source(QStringLiteral("files"))};
    for (const QString &id : m_cloudOrder)
        list << m_cloud.value(id);
    return list;
}

bool PaneroActivity::inScope(const QString &source, const QString &selected)
{
    if (selected.isEmpty())
        return true;
    if (selected == QLatin1String("cloud"))
        return source != QLatin1String("files");
    return source == selected;
}

PaneroActivitySource PaneroActivity::cloudOverall() const
{
    PaneroActivitySource all;
    all.id = QStringLiteral("cloud");
    all.label = i18n("All cloud drives");
    all.icon = m_cloudOrder.size() == 1 ? m_cloud.value(m_cloudOrder.first()).icon : Icon(QStringLiteral("folder-cloud"));
    if (m_cloudOrder.size() == 1)
        all.folder = m_cloud.value(m_cloudOrder.first()).folder;
    QStringList problems, busy, paused, upToDate, offline;
    for (const QString &id : m_cloudOrder) {
        const PaneroActivitySource &s = m_cloud[id];
        switch (s.state) {
        case PaneroActivitySource::Error:
            problems << s.label;
            break;
        case PaneroActivitySource::Syncing:
            busy << s.label;
            break;
        case PaneroActivitySource::Paused:
            paused << s.label;
            break;
        case PaneroActivitySource::Offline:
            offline << s.label;
            break;
        default:
            upToDate << s.label;
        }
    }
    int running = 0;
    for (const PaneroActivityTransfer &t : transfers())
        running += t.source != QLatin1String("files");
    if (m_cloudOrder.size() == 1) {
        // one drive: its own words
        const PaneroActivitySource &only = m_cloud[m_cloudOrder.first()];
        all.state = only.state;
        all.status = only.status;
        all.detail = only.detail;
        all.actionText = only.actionText;
        all.action = only.action;
    } else if (!problems.isEmpty()) {
        all.state = PaneroActivitySource::Error;
        all.status = i18n("Needs attention");
        all.detail = problems.join(QStringLiteral(", "));
    } else if (!busy.isEmpty()) {
        all.state = PaneroActivitySource::Syncing;
        all.status = running ? i18np("1 transfer running", "%1 transfers running", running) : i18n("Working");
        all.detail = busy.join(QStringLiteral(", "));
    } else if (!paused.isEmpty()) {
        all.state = PaneroActivitySource::Paused;
        all.status = i18n("Paused");
        all.detail = paused.join(QStringLiteral(", "));
    } else if (!upToDate.isEmpty()) {
        all.state = PaneroActivitySource::UpToDate;
        all.status = i18n("Up to date");
        all.detail = offline.isEmpty() ? upToDate.join(QStringLiteral(", "))
                                       : i18nc("drives up to date; drives not connected", "%1 · not connected: %2",
                                               upToDate.join(QStringLiteral(", ")), offline.join(QStringLiteral(", ")));
    } else {
        all.state = PaneroActivitySource::Offline;
        all.status = i18n("Not connected");
        all.detail = i18n("Open a drive to connect it.");
    }
    return all;
}

PaneroActivitySource PaneroActivity::source(const QString &id) const
{
    if (id == QLatin1String("cloud"))
        return cloudOverall();
    if (id != QLatin1String("files"))
        return m_cloud.value(id);
    PaneroActivitySource files;
    files.id = id;
    files.label = i18n("Files");
    files.icon = Icon(QStringLiteral("folder"));
    int running = 0, paused = 0;
    QString first;
    for (KrJob *job : m_jobOrder) {
        const PaneroActivityTransfer &t = m_jobs.value(job).transfer;
        ++running;
        paused += t.paused;
        if (first.isEmpty())
            first = t.name;
    }
    if (running > 0 && paused == running) {
        files.state = PaneroActivitySource::Paused;
        files.status = i18np("1 operation paused", "%1 operations paused", running);
        files.detail = first;
    } else if (running > 0) {
        files.state = PaneroActivitySource::Syncing;
        files.status = i18np("1 operation running", "%1 operations running", running);
        files.detail = first;
    } else {
        files.state = PaneroActivitySource::UpToDate;
        files.status = i18n("Nothing running");
        for (const PaneroActivityEntry &e : m_history) {
            if (e.source == QLatin1String("files")) {
                files.detail = i18nc("last file operation: what, item, time", "Last: %1 %2 · %3", actionText(e.action), e.name,
                                     QLocale().toString(e.when.time(), QLocale::ShortFormat));
                break;
            }
        }
    }
    return files;
}

PaneroActivitySource PaneroActivity::overall() const
{
    PaneroActivitySource all;
    all.label = i18n("All activity");
    all.icon = Icon(QStringLiteral("view-list-details"));
    QStringList busy, paused, problems;
    for (const PaneroActivitySource &s : sources()) {
        if (s.state == PaneroActivitySource::Error)
            problems << s.label;
        else if (s.state == PaneroActivitySource::Syncing)
            busy << s.label;
        else if (s.state == PaneroActivitySource::Paused)
            paused << s.label;
    }
    const int running = transfers().size();
    if (!problems.isEmpty()) {
        all.state = PaneroActivitySource::Error;
        all.status = i18n("Needs attention");
        all.detail = problems.join(QStringLiteral(", "));
    } else if (!busy.isEmpty()) {
        all.state = PaneroActivitySource::Syncing;
        all.status = running ? i18np("1 operation running", "%1 operations running", running) : i18n("Working");
        all.detail = busy.join(QStringLiteral(", "));
    } else if (!paused.isEmpty()) {
        // dev.5: a paused copy is not "up to date" (Files said "1 operation paused")
        all.state = PaneroActivitySource::Paused;
        all.status = running ? i18np("1 operation paused", "%1 operations paused", running) : i18n("Paused");
        all.detail = paused.join(QStringLiteral(", "));
    } else {
        all.state = PaneroActivitySource::UpToDate;
        all.status = i18n("Everything is up to date");
        all.detail = m_cloudOrder.isEmpty() ? i18n("No operations running") : i18n("Files and cloud drives");
    }
    return all;
}

QList<PaneroActivityTransfer> PaneroActivity::transfers() const
{
    QList<PaneroActivityTransfer> list;
    for (KrJob *job : m_jobOrder)
        list << m_jobs.value(job).transfer;
    list << m_singles;
    for (const QString &id : m_cloudOrder)
        list << m_cloudTransfers.value(id);
    return list;
}

// ---- file jobs ------------------------------------------------------------------

void PaneroActivity::trackJob(KrJob *job, const std::function<void(KrJob *)> &showDetails)
{
    if (!job || m_jobs.contains(job))
        return;
    Job entry;
    entry.job = job;
    PaneroActivityTransfer &t = entry.transfer;
    t.key = QStringLiteral("job:%1").arg(quintptr(job), 0, 16);
    t.name = PaneroJobWindow::activityTitle(job, &t.paths);
    t.source = QStringLiteral("files");
    t.queued = !job->kioJob();
    t.state = t.queued ? i18n("Queued") : QString();
    const QPointer<KrJob> guarded(job);
    t.pauseResume = [guarded]() {
        if (!guarded)
            return;
        if (guarded->isRunning())
            guarded->pause();
        else
            guarded->start();
    };
    t.cancel = [guarded]() {
        if (guarded)
            guarded->cancel();
    };
    t.details = [guarded, showDetails]() {
        if (guarded && showDetails)
            showDetails(guarded);
    };
    m_jobs.insert(job, entry);
    m_jobOrder.prepend(job);
    if (job->kioJob())
        jobStarted(job, job->kioJob());
    else
        connect(job, &KrJob::started, this, [this, job](KIO::Job *kjob) { jobStarted(job, kjob); });
    connect(job, &KrJob::terminated, this, &PaneroActivity::jobEnded);
    scheduleChanged();
}

void PaneroActivity::jobStarted(KrJob *job, KJob *kjob)
{
    auto update = [this, job]() {
        auto it = m_jobs.find(job);
        if (it == m_jobs.end() || !it->job)
            return;
        KJob *k = job->kioJob();
        PaneroActivityTransfer &t = it->transfer;
        t.name = PaneroJobWindow::activityTitle(job, &t.paths);
        t.queued = !k;
        t.paused = job->isPaused();
        t.state = t.paused ? i18n("Paused") : t.queued ? i18n("Queued") : QString();
        if (k) {
            t.percent = int(k->percent());
            const qulonglong total = k->totalAmount(KJob::Bytes);
            t.total = total > 0 ? qint64(total) : -1;
            t.done = total > 0 ? qint64(k->processedAmount(KJob::Bytes)) : -1;
            const qulonglong files = k->totalAmount(KJob::Files);
            t.filesTotal = files > 0 ? qint64(files) : -1;
            t.filesDone = files > 0 ? qint64(k->processedAmount(KJob::Files)) : -1;
            if (job->type() == KrJob::Pack && t.total > 0 && qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                fprintf(stderr, "ui: activity pack done=%lld total=%lld files=%lld/%lld\n", t.done, t.total, t.filesDone, t.filesTotal);
        }
        if (t.paused)
            t.rate = 0;
        scheduleChanged();
    };
    connect(kjob, &KJob::percentChanged, this, update);
    connect(kjob, &KJob::processedAmountChanged, this, update);
    connect(kjob, &KJob::totalAmountChanged, this, update);
    connect(kjob, &KJob::suspended, this, update);
    // packing says which file it packs now (C3, D-060)
    connect(kjob, &KJob::infoMessage, this, [this, job](KJob *, const QString &text) {
        auto it = m_jobs.find(job);
        if (it == m_jobs.end() || job->type() != KrJob::Pack)
            return;
        it->transfer.current = text;
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            fprintf(stderr, "ui: activity packing %s\n", qPrintable(text));
        scheduleChanged();
    });
    connect(kjob, &KJob::resumed, this, update);
    connect(kjob, &KJob::speed, this, [this, job](KJob *, unsigned long bytesPerSecond) {
        auto it = m_jobs.find(job);
        if (it == m_jobs.end())
            return;
        it->transfer.rate = job->isPaused() ? 0 : qint64(bytesPerSecond);
        scheduleChanged();
    });
    // which of the items are folders, and where each one went (Show)
    if (auto *copy = qobject_cast<KIO::CopyJob *>(kjob)) {
        connect(copy, &KIO::CopyJob::copyingDone, this,
                [this, job](KIO::Job *, const QUrl &from, const QUrl &to, const QDateTime &, bool directory, bool) {
                    auto it = m_jobs.find(job);
                    if (it == m_jobs.end() || !job->sources().contains(from))
                        return;
                    if (directory)
                        it->folders.insert(from.toString());
                    it->placed = to; // the top item's new place (one item: Show)
                });
        connect(copy, &KIO::CopyJob::copyingLinkDone, this,
                [this, job](KIO::Job *, const QUrl &from, const QString &, const QUrl &to) {
                    auto it = m_jobs.find(job);
                    if (it != m_jobs.end() && job->sources().contains(from))
                        it->placed = to;
                });
    }
    update();
}

void PaneroActivity::jobEnded(KrJob *job)
{
    auto it = m_jobs.find(job);
    if (it == m_jobs.end())
        return;
    const Job ended = it.value();
    m_jobs.erase(it);
    m_jobOrder.removeAll(job);
    scheduleChanged();

    PaneroActivityEntry e;
    switch (job->type()) {
    case KrJob::Copy: e.action = PaneroActivityEntry::Copied; break;
    case KrJob::Move: e.action = PaneroActivityEntry::Moved; break;
    case KrJob::Link: e.action = PaneroActivityEntry::Linked; break;
    case KrJob::Trash: e.action = PaneroActivityEntry::Trashed; break;
    case KrJob::Delete: e.action = PaneroActivityEntry::Deleted; break;
    case KrJob::Pack: e.action = PaneroActivityEntry::Compressed; break;
    case KrJob::Unpack: e.action = PaneroActivityEntry::Extracted; break;
    case KrJob::Test:
        return; // nothing changed
    }
    const QList<QUrl> sources = job->sources();
    const QUrl dest = job->destination();
    e.source = QStringLiteral("files");
    e.when = QDateTime::currentDateTime();
    e.multiple = sources.size() != 1;
    e.name = sources.size() == 1 ? itemName(sources.first()) : i18np("1 item", "%1 items", sources.size());
    if (sources.size() == 1) {
        const QString key = sources.first().toString();
        e.folder = ended.folders.contains(key) || m_knownFolders.contains(key);
    }
    for (const QUrl &url : sources)
        m_knownFolders.remove(url.toString());

    const QUrl placed = ended.placed; // copyingDone: where the single item went
    switch (e.action) {
    case PaneroActivityEntry::Copied:
    case PaneroActivityEntry::Moved:
    case PaneroActivityEntry::Linked:
        e.where = i18nc("history: destination folder", "to %1", placeName(sources.size() == 1 && placed.isValid() ? parentOf(placed) : dest));
        e.show = sources.size() == 1 && placed.isValid() ? placed : dest;
        break;
    case PaneroActivityEntry::Extracted:
        e.where = i18nc("history: destination folder", "to %1", placeName(dest));
        e.show = dest;
        break;
    case PaneroActivityEntry::Compressed:
        e.where = i18nc("history: archive", "into %1", itemName(dest));
        e.show = dest;
        break;
    case PaneroActivityEntry::Trashed:
        e.where = i18nc("history: folder", "in %1", placeName(parentOf(sources.value(0))));
        e.show = QUrl(QStringLiteral("trash:/"));
        break;
    default:
        e.where = i18nc("history: folder", "in %1", placeName(parentOf(sources.value(0))));
        break;
    }
    const KJob *k = job->kioJob();
    if (!k || k->error() == KJob::KilledJobError) {
        e.result = PaneroActivityEntry::Canceled;
        e.show = QUrl();
    } else if (k->error()) {
        e.result = PaneroActivityEntry::Failed;
        e.detail = k->errorString();
        if (e.action != PaneroActivityEntry::Trashed)
            e.show = QUrl();
    }
    record(e);
}

void PaneroActivity::noteFolders(const QList<QUrl> &urls)
{
    for (const QUrl &url : urls)
        m_knownFolders.insert(url.toString());
}

void PaneroActivity::recordRename(const QUrl &from, const QUrl &to, bool folder)
{
    PaneroActivityEntry e;
    e.action = PaneroActivityEntry::Renamed;
    e.name = itemName(to);
    e.where = i18nc("history: folder", "in %1", placeName(parentOf(to)));
    e.detail = i18nc("history: the old name", "was %1", itemName(from));
    e.source = QStringLiteral("files");
    e.when = QDateTime::currentDateTime();
    e.show = to;
    e.folder = folder;
    record(e);
}

void PaneroActivity::record(const PaneroActivityEntry &entry)
{
    m_history.prepend(entry);
    while (m_history.size() > KeepEntries)
        m_history.removeLast();
    ++m_revision;
    scheduleSave();
    scheduleChanged();
}

// ---- cloud ------------------------------------------------------------------------

void PaneroActivity::setCloudSource(const PaneroActivitySource &source)
{
    if (!m_cloud.contains(source.id)) {
        m_cloudOrder << source.id;
        std::sort(m_cloudOrder.begin(), m_cloudOrder.end(), [this, &source](const QString &a, const QString &b) {
            const QString la = a == source.id ? source.label : m_cloud.value(a).label;
            const QString lb = b == source.id ? source.label : m_cloud.value(b).label;
            return la.localeAwareCompare(lb) < 0;
        });
    } else {
        const PaneroActivitySource &old = m_cloud[source.id];
        if (old.label == source.label && old.state == source.state && old.status == source.status && old.detail == source.detail
            && old.folder == source.folder && old.actionText == source.actionText) {
            m_cloud[source.id].action = source.action; // it may concern another folder now
            return;
        }
    }
    m_cloud.insert(source.id, source);
    scheduleChanged();
}

void PaneroActivity::removeCloudSource(const QString &id)
{
    if (!m_cloud.remove(id))
        return;
    m_cloudOrder.removeAll(id);
    m_cloudTransfers.remove(id);
    scheduleChanged();
}

void PaneroActivity::setCloudTransfers(const QString &id, const QList<PaneroActivityTransfer> &transfers)
{
    if (transfers.isEmpty() && !m_cloudTransfers.contains(id))
        return;
    if (transfers.isEmpty())
        m_cloudTransfers.remove(id);
    else
        m_cloudTransfers.insert(id, transfers);
    scheduleChanged();
}

void PaneroActivity::setTransfer(const PaneroActivityTransfer &transfer)
{
    for (PaneroActivityTransfer &t : m_singles) {
        if (t.key == transfer.key) {
            t = transfer;
            scheduleChanged();
            return;
        }
    }
    m_singles.prepend(transfer);
    scheduleChanged();
}

QList<PaneroActivityTransfer> PaneroActivity::writing() const
{
    QList<PaneroActivityTransfer> result;
    for (const PaneroActivityTransfer &t : m_singles) {
        if (t.writes)
            result.append(t);
    }
    return result;
}

void PaneroActivity::removeTransfer(const QString &key)
{
    for (int i = 0; i < m_singles.size(); ++i) {
        if (m_singles.at(i).key == key) {
            m_singles.removeAt(i);
            scheduleChanged();
            return;
        }
    }
}

// ---- the user ---------------------------------------------------------------------

void PaneroActivity::clearHistory(const QString &scope)
{
    const auto before = m_history.size();
    m_history.erase(std::remove_if(m_history.begin(), m_history.end(),
                                   [&scope](const PaneroActivityEntry &e) { return inScope(e.source, scope); }),
                    m_history.end());
    if (m_history.size() == before)
        return;
    ++m_revision;
    scheduleSave();
    scheduleChanged();
}

void PaneroActivity::show(const QUrl &url) const
{
    if (m_show && url.isValid())
        m_show(url);
}

void PaneroActivity::setWatched(bool watched)
{
    const bool before = m_watchers > 0;
    m_watchers = qMax(0, m_watchers + (watched ? 1 : -1));
    if (before != (m_watchers > 0))
        emit watchedChanged(m_watchers > 0);
}

QString PaneroActivity::actionText(PaneroActivityEntry::Action action)
{
    switch (action) {
    case PaneroActivityEntry::Trashed:
        return PANERO_TEXT(i18n("Moved to Trash"), i18n("Moved to Recycle Bin"));
    case PaneroActivityEntry::Deleted:
        return i18n("Deleted permanently");
    case PaneroActivityEntry::Copied:
        return i18n("Copied");
    case PaneroActivityEntry::Moved:
        return i18n("Moved");
    case PaneroActivityEntry::Linked:
        return i18n("Linked");
    case PaneroActivityEntry::Renamed:
        return i18n("Renamed");
    case PaneroActivityEntry::Compressed:
        return i18n("Compressed");
    case PaneroActivityEntry::Extracted:
        return i18n("Extracted");
    case PaneroActivityEntry::Downloaded:
        return i18n("Downloaded");
    case PaneroActivityEntry::Uploaded:
        return i18n("Uploaded");
    case PaneroActivityEntry::Changed:
        return i18n("Changed");
    case PaneroActivityEntry::Created:
        return i18n("Created");
    }
    return QString();
}

QIcon PaneroActivity::actionIcon(PaneroActivityEntry::Action action)
{
    switch (action) {
    case PaneroActivityEntry::Trashed:
        return Icon(QStringLiteral("user-trash"));
    case PaneroActivityEntry::Deleted:
        return Icon(QStringLiteral("edit-delete"));
    case PaneroActivityEntry::Copied:
        return Icon(QStringLiteral("edit-copy"));
    case PaneroActivityEntry::Moved:
        return Icon(QStringLiteral("edit-move"), Icon(QStringLiteral("go-next")));
    case PaneroActivityEntry::Linked:
        return Icon(QStringLiteral("insert-link"));
    case PaneroActivityEntry::Renamed:
        return Icon(QStringLiteral("edit-rename"));
    case PaneroActivityEntry::Compressed:
        return Icon(QStringLiteral("archive-insert"));
    case PaneroActivityEntry::Extracted:
        return Icon(QStringLiteral("archive-extract"));
    case PaneroActivityEntry::Downloaded:
        return Icon(QStringLiteral("cloud-download"), Icon(QStringLiteral("go-down")));
    case PaneroActivityEntry::Uploaded:
        return Icon(QStringLiteral("cloud-upload"), Icon(QStringLiteral("go-up")));
    case PaneroActivityEntry::Changed:
        return Icon(QStringLiteral("document-edit"));
    case PaneroActivityEntry::Created:
        return Icon(QStringLiteral("document-new"));
    }
    return QIcon();
}

// ---- kept between sessions ----------------------------------------------------------

QString PaneroActivity::historyFile() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/panero/activity.json");
}

void PaneroActivity::load()
{
    QFile file(historyFile());
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonArray list = QJsonDocument::fromJson(file.read(4 * 1024 * 1024)).array();
    const QDateTime oldest = QDateTime::currentDateTime().addDays(-KeepDays);
    for (const QJsonValue &value : list) {
        const QJsonObject o = value.toObject();
        PaneroActivityEntry e;
        const QString action = o.value(QStringLiteral("action")).toString();
        int index = -1;
        for (int i = 0; i < ActionCount; ++i) {
            if (action == QLatin1String(ActionNames[i]))
                index = i;
        }
        e.when = QDateTime::fromString(o.value(QStringLiteral("when")).toString(), Qt::ISODate);
        if (index < 0 || !e.when.isValid() || e.when < oldest)
            continue;
        e.action = PaneroActivityEntry::Action(index);
        e.name = o.value(QStringLiteral("name")).toString();
        e.where = o.value(QStringLiteral("where")).toString();
        e.source = o.value(QStringLiteral("source")).toString(QStringLiteral("files"));
        e.show = QUrl(o.value(QStringLiteral("show")).toString());
        e.folder = o.value(QStringLiteral("folder")).toBool();
        e.multiple = o.value(QStringLiteral("multiple")).toBool();
        const QString result = o.value(QStringLiteral("result")).toString();
        e.result = result == QLatin1String("failed") ? PaneroActivityEntry::Failed
            : result == QLatin1String("canceled")    ? PaneroActivityEntry::Canceled
                                                     : PaneroActivityEntry::Done;
        e.detail = o.value(QStringLiteral("detail")).toString();
        m_history << e;
        if (m_history.size() >= KeepEntries)
            break;
    }
}

void PaneroActivity::scheduleSave()
{
    m_save.start();
}

void PaneroActivity::save()
{
    m_save.stop();
    const QDateTime oldest = QDateTime::currentDateTime().addDays(-KeepDays);
    QJsonArray list;
    for (const PaneroActivityEntry &e : qAsConst(m_history)) {
        if (e.when < oldest)
            continue;
        QJsonObject o;
        o.insert(QStringLiteral("action"), QLatin1String(ActionNames[e.action]));
        o.insert(QStringLiteral("name"), e.name);
        o.insert(QStringLiteral("where"), e.where);
        o.insert(QStringLiteral("source"), e.source);
        o.insert(QStringLiteral("when"), e.when.toString(Qt::ISODate));
        if (e.show.isValid())
            o.insert(QStringLiteral("show"), e.show.toString());
        if (e.folder)
            o.insert(QStringLiteral("folder"), true);
        if (e.multiple)
            o.insert(QStringLiteral("multiple"), true);
        if (e.result != PaneroActivityEntry::Done)
            o.insert(QStringLiteral("result"), e.result == PaneroActivityEntry::Failed ? QStringLiteral("failed") : QStringLiteral("canceled"));
        if (!e.detail.isEmpty())
            o.insert(QStringLiteral("detail"), e.detail);
        list << o;
    }
    const QString path = historyFile();
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner); // names of the user's files
    file.write(QJsonDocument(list).toJson(QJsonDocument::Compact));
    file.commit();
}

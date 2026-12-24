/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#include "panerocloudtransfers.h"

#include "panerocloud.h"
#include "panerocloudutils.h"
#include "panerooffline.h"
#include "panerorclone.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QSet>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>

#include <KI18n/KLocalizedString>

namespace PaneroCloudTransfers
{
bool Row::operator==(const Row &other) const
{
    return name == other.name && state == other.state && bytes == other.bytes
        && total == other.total && bytesPerSecond == other.bytesPerSecond && details == other.details;
}

namespace
{
/// the same file downloaded again within this time is one history entry (previews, reopening)
constexpr qint64 DownloadRepeatMs = 10 * 60 * 1000;
/// a drive with waiting uploads that cannot be connected is tried again (seconds)
constexpr int ConnectAgain = 5 * 60;

bool tracing()
{
    static const bool on = qEnvironmentVariableIsSet("PANERO_CLOUD_TRANSFER_TRACE");
    return on;
}

QString fileName(const QString &path)
{
    return path.section(QLatin1Char('/'), -1);
}

/// "OneDrive › Photos › 2024" for "Photos/2024/IMG.jpg"
QString placeOf(const QString &label, const QString &path)
{
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList place{label};
    for (int i = 0; i + 1 < parts.size(); ++i)
        place << parts.at(i);
    return place.join(QStringLiteral(" › "));
}

QString stripLocalBackend(QString fs)
{
    if (fs.startsWith(QLatin1String(":local:")) || fs.startsWith(QLatin1String(":local{"))) {
        const int end = fs.indexOf(QLatin1Char(':'), 1);
        if (end > 0)
            fs.remove(0, end + 1);
    }
    return fs;
}

class Transfers : public QObject
{
public:
    explicit Transfers(QObject *parent);
    void start(const Sink &sink);
    quint64 begin(const QString &remote, std::function<void()> cancel);
    void setOffline(quint64 id, const QList<Row> &rows);
    void finish(quint64 id, const Row &result);

private:
    struct Drive {
        QList<PaneroActivityTransfer> running; ///< uploads and downloads of the last answer
        QSet<QString> observed;  ///< finished transfers already looked at
        QSet<QString> failed;    ///< uploads that failed and wait for another try
        QHash<QString, qint64> downloaded; ///< name → when it was put in the history (ms since epoch)
        QString lastError;
        QDateTime lastUpload;
        int retrying = 0;
        bool statusAvailable = false;
        bool answered = false;  ///< a first answer came
        bool adopted = false;   ///< mounted before Panero followed it: its old transfers are not new
        int waiting = 0;        ///< not connected: files in its cache that are not uploaded
        bool leave = false;     ///< the user disconnected it: not connected again by itself
    };
    struct Offline {
        QString drive;
        Row row{QString(), Scanning, 0, -1, QString()};
        QElapsedTimer sample;
        qint64 previousBytes = 0;
        qint64 bytesPerSecond = 0;
        std::function<void()> cancel;
    };

    void tick();
    void poll();
    void updateDrive(const QString &id, const QJsonObject &data);
    void publish();
    void lookForWaiting();
    void countWaiting(const QString &id, bool connect);
    void connectWaiting();
    bool offlineState(const PaneroCloud::Entry &entry, PaneroActivitySource *source) const;
    QString label(const QString &id) const;
    QString localPath(const QString &id, const QString &name) const;
    void record(const QString &id, PaneroActivityEntry::Action action, const QString &name,
                PaneroActivityEntry::Result result, const QString &detail);

    Sink m_sink;
    bool m_started = false;
    QTimer m_timer;
    int m_ticks = 0;
    QHash<QString, Drive> m_drives;
    QSet<QString> m_polling;
    QSet<QString> m_looked;    ///< drives asked for waiting uploads
    QSet<QString> m_published; ///< sources given to the Activity
    QHash<quint64, Offline> m_offline;
    quint64 m_nextOffline = 0;
};

Transfers::Transfers(QObject *parent) : QObject(parent)
{
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &Transfers::tick);
}

void Transfers::start(const Sink &sink)
{
    if (m_started)
        return;
    m_started = true;
    m_sink = sink;
    auto *cloud = PaneroCloud::instance();
    // drives that are already mounted (another Panero window mounted them): what they
    // finished before is not news
    for (const auto &entry : cloud->entries()) {
        if (entry.isRclone() && cloud->isMounted(entry.id))
            m_drives[entry.id].adopted = true;
    }
    connect(cloud, &PaneroCloud::entriesChanged, this, [this]() {
        lookForWaiting();
        poll();
        publish();
    });
    connect(cloud, &PaneroCloud::mounted, this, [this](const QString &id) {
        m_drives[id].waiting = 0;
        m_drives[id].leave = false;
        poll();
        publish();
    });
    connect(cloud, &PaneroCloud::folderGone, this, [this](const QString &id, const QString &, const QString &, bool byItself) {
        m_drives[id].leave = !byItself;
    });
    connect(PaneroOffline::instance(), &PaneroOffline::changed, this, &Transfers::publish);
    connect(cloud, &PaneroCloud::mountFailed, this, &Transfers::publish);
    connect(cloud, &PaneroCloud::unmounted, this, [this](const QString &id) {
        Drive &drive = m_drives[id];
        drive.running.clear();
        drive.observed.clear();
        drive.failed.clear();
        drive.retrying = 0;
        drive.statusAvailable = false;
        drive.answered = false;
        drive.adopted = false;
        countWaiting(id, false);
        publish();
    });
    m_timer.start();
    lookForWaiting();
    poll();
    publish();
}

// once for each drive, when it is known
void Transfers::lookForWaiting()
{
    for (const auto &entry : PaneroCloud::instance()->entries()) {
        if (!entry.isRclone() || m_looked.contains(entry.id))
            continue;
        m_looked.insert(entry.id);
        m_drives[entry.id];
        if (!PaneroCloud::instance()->isMounted(entry.id))
            countWaiting(entry.id, true);
    }
}

void Transfers::tick()
{
    // every second while the Activity is on screen, every 5 seconds otherwise
    ++m_ticks;
    const bool watched = m_sink.watched && m_sink.watched();
    if (watched || m_ticks % 5 == 0)
        poll();
    if (m_ticks % ConnectAgain == 0)
        connectWaiting();
}

// files that were written to the drive before it was disconnected (Panero quit, the
// computer was switched off) are uploaded only while it is connected
void Transfers::countWaiting(const QString &id, bool connect)
{
    const PaneroCloud::Entry entry = PaneroCloud::instance()->entry(id);
    if (!entry.isRclone())
        return;
    const QString cache = PaneroRclone::cacheDir(entry.rcloneRemote);
    auto *count = new QFutureWatcher<int>(this);
    QObject::connect(count, &QFutureWatcher<int>::finished, this, [this, count, id, connect]() {
        count->deleteLater();
        if (!m_drives.contains(id) || PaneroCloud::instance()->isMounted(id))
            return;
        m_drives[id].waiting = count->result();
        publish();
        if (connect)
            connectWaiting();
    });
    count->setFuture(QtConcurrent::run([cache]() { return PaneroCloudUtils::dirtyCacheEntries(cache); }));
}

void Transfers::connectWaiting()
{
    auto *cloud = PaneroCloud::instance();
    for (const auto &entry : cloud->entries()) {
        const Drive drive = m_drives.value(entry.id);
        if (entry.isRclone() && drive.waiting > 0 && !drive.leave && !cloud->isMounted(entry.id) && !cloud->isMounting(entry.id)
            && PaneroCloud::rcloneAvailable() && PaneroCloud::fuseAvailable())
            cloud->mount(entry, true);
    }
}

// what the folders kept on this device need; false: nothing
bool Transfers::offlineState(const PaneroCloud::Entry &entry, PaneroActivitySource *s) const
{
    const auto *offline = PaneroOffline::instance();
    const QString id = entry.id;
    QStringList failed;
    QString why;
    for (const QString &pin : offline->pins(entry.rcloneRemote)) {
        const PaneroOffline::PinStatus st = offline->status(entry.rcloneRemote, pin);
        const QString name = pin.isEmpty() ? entry.label : fileName(pin);
        if (st.needsAnswer()) {
            s->state = PaneroActivitySource::Error;
            s->status = i18n("“%1” waits for your answer", name);
            s->detail = st.error;
            s->actionText = i18n("Solve…");
            s->action = [this, id]() {
                if (m_sink.solveOffline)
                    m_sink.solveOffline(id);
            };
            return true;
        }
        if (!st.error.isEmpty() && !st.problem.noConnection) {
            failed << name;
            why = st.error;
        }
    }
    if (failed.isEmpty())
        return false;
    s->state = PaneroActivitySource::Error;
    s->status = failed.count() == 1 ? i18n("“%1” is not synchronized", failed.first())
                                    : i18np("1 folder is not synchronized", "%1 folders are not synchronized", failed.count());
    s->detail = why;
    s->actionText = i18n("Offline Files…");
    s->action = [this, id]() {
        if (m_sink.showOffline)
            m_sink.showOffline(id);
    };
    return true;
}

QString Transfers::label(const QString &id) const
{
    for (const auto &entry : PaneroCloud::instance()->entries()) {
        if (entry.id == id)
            return entry.label;
    }
    return id.mid(id.indexOf(QLatin1Char(':')) + 1);
}

QString Transfers::localPath(const QString &id, const QString &name) const
{
    const auto *cloud = PaneroCloud::instance();
    if (!cloud->isMounted(id))
        return {};
    return cloud->mountPath(id) + QLatin1Char('/') + name;
}

void Transfers::record(const QString &id, PaneroActivityEntry::Action action, const QString &name,
                       PaneroActivityEntry::Result result, const QString &detail)
{
    if (!m_sink.record)
        return;
    PaneroActivityEntry e;
    e.action = action;
    e.name = fileName(name);
    e.source = id;
    e.when = QDateTime::currentDateTime();
    e.where = action == PaneroActivityEntry::Uploaded ? i18nc("uploaded to a place", "to %1", placeOf(label(id), name))
                                                      : i18nc("downloaded from a place", "from %1", placeOf(label(id), name));
    const QString path = localPath(id, name);
    if (!path.isEmpty())
        e.show = QUrl::fromLocalFile(path);
    e.result = result;
    e.detail = detail;
    m_sink.record(e);
}

quint64 Transfers::begin(const QString &remote, std::function<void()> cancel)
{
    const quint64 id = ++m_nextOffline;
    Offline offline;
    offline.drive = QStringLiteral("rclone:") + remote;
    offline.row = Row{i18n("Make Available Offline"), Scanning, 0, -1, {}};
    offline.sample.start();
    offline.cancel = std::move(cancel);
    m_offline.insert(id, offline);
    publish();
    return id;
}

void Transfers::setOffline(quint64 id, const QList<Row> &rows)
{
    auto it = m_offline.find(id);
    if (it == m_offline.end() || rows.isEmpty())
        return;
    Row row = rows.first();
    const qint64 age = it->sample.elapsed();
    if (age >= 650) {
        it->bytesPerSecond = qMax<qint64>(0, qint64(1000.0 * double(row.bytes - it->previousBytes) / double(age)));
        it->previousBytes = row.bytes;
        it->sample.restart();
    }
    row.bytesPerSecond = it->bytesPerSecond;
    if (it->row == row)
        return;
    it->row = row;
    publish();
}

void Transfers::finish(quint64 id, const Row &result)
{
    const Offline offline = m_offline.take(id);
    if (offline.drive.isEmpty())
        return;
    if (m_sink.record) {
        PaneroActivityEntry e;
        e.action = PaneroActivityEntry::Downloaded;
        e.name = result.name;
        e.multiple = true;
        e.source = offline.drive;
        e.when = QDateTime::currentDateTime();
        e.where = i18nc("made available offline from a drive", "for offline use from %1", label(offline.drive));
        e.result = result.state == AvailableOffline ? PaneroActivityEntry::Done
            : result.state == Canceled              ? PaneroActivityEntry::Canceled
                                                    : PaneroActivityEntry::Failed;
        e.detail = result.details;
        m_sink.record(e);
    }
    if (tracing())
        qInfo() << "Panero offline download completion:" << (result.state == AvailableOffline ? "available" : "unfinished");
    publish();
}

void Transfers::poll()
{
    const auto *cloud = PaneroCloud::instance();
    for (const auto &entry : cloud->entries()) {
        if (!entry.isRclone() || !cloud->isMounted(entry.id) || m_polling.contains(entry.id))
            continue;
        m_polling.insert(entry.id);
        const QString id = entry.id;
        cloud->readTransferStatus(id, this, [this, id](const QJsonObject &data) {
            m_polling.remove(id);
            if (PaneroCloud::instance()->isMounted(id))
                updateDrive(id, data);
        });
    }
}

void Transfers::updateDrive(const QString &id, const QJsonObject &data)
{
    Drive &drive = m_drives[id];
    const bool firstAnswer = !drive.answered;
    drive.answered = true;
    if (data.isEmpty()) {
        const bool changed = drive.statusAvailable || !drive.running.isEmpty();
        drive.statusAvailable = false;
        drive.running.clear();
        if (changed || firstAnswer)
            publish();
        return;
    }
    const QString cache = data.value(QStringLiteral("cache")).toString();
    const QString driveLabel = label(id);
    const bool offlineRunning = std::any_of(m_offline.cbegin(), m_offline.cend(), [&id](const Offline &o) { return o.drive == id; });

    // ---- what is moving now
    struct Moving {
        qint64 bytes = -1;
        qint64 rate = 0;
    };
    QHash<QString, Moving> uploading;
    QList<PaneroActivityTransfer> downloads;
    const auto queueItems = data.value(QStringLiteral("vfs/queue")).toObject().value(QStringLiteral("queue")).toArray();
    QSet<QString> queued;
    for (const auto &value : queueItems)
        queued.insert(value.toObject().value(QStringLiteral("name")).toString());
    const auto moving = data.value(QStringLiteral("core/stats")).toObject().value(QStringLiteral("transferring")).toArray();
    for (const auto &value : moving) {
        const auto t = value.toObject();
        const QString name = t.value(QStringLiteral("name")).toString();
        if (name.isEmpty())
            continue;
        const qint64 rate = qint64(qMax(0.0, t.value(QStringLiteral("speedAvg")).toDouble(t.value(QStringLiteral("speed")).toDouble())));
        const qint64 bytes = qint64(t.value(QStringLiteral("bytes")).toDouble());
        const QString srcFs = stripLocalBackend(t.value(QStringLiteral("srcFs")).toString());
        const QString dstFs = t.value(QStringLiteral("dstFs")).toString();
        const bool upload = queued.contains(name) || (!cache.isEmpty() && srcFs.startsWith(cache));
        if (upload) {
            Moving m;
            m.bytes = bytes;
            m.rate = rate;
            uploading.insert(name, m);
            continue;
        }
        if (!dstFs.isEmpty() || offlineRunning)
            continue; // a move or copy on the drive itself, or part of an offline copy (its own row)
        PaneroActivityTransfer d;
        d.key = QStringLiteral("download:%1/%2").arg(id, name);
        d.name = fileName(name);
        d.source = id;
        d.where = placeOf(driveLabel, name);
        d.done = bytes;
        d.total = qint64(t.value(QStringLiteral("size")).toDouble(-1));
        d.rate = rate;
        d.percent = d.total > 0 ? int(qBound<qint64>(0, 100 * bytes / d.total, 100)) : -1;
        downloads.append(d);
    }

    QList<PaneroActivityTransfer> running;
    int retrying = 0;
    for (const auto &value : queueItems) {
        const auto item = value.toObject();
        const QString name = item.value(QStringLiteral("name")).toString();
        if (name.isEmpty())
            continue;
        PaneroActivityTransfer u;
        u.key = QStringLiteral("upload:%1/%2").arg(id, name);
        u.name = fileName(name);
        u.source = id;
        u.where = placeOf(driveLabel, name);
        u.upload = true;
        u.total = qint64(item.value(QStringLiteral("size")).toDouble(-1));
        const bool active = item.value(QStringLiteral("uploading")).toBool();
        const int tries = item.value(QStringLiteral("tries")).toInt();
        if (active) {
            const Moving m = uploading.value(name);
            u.done = m.bytes;
            u.rate = m.rate;
            u.percent = u.total > 0 && m.bytes >= 0 ? int(qBound<qint64>(0, 100 * m.bytes / u.total, 100)) : -1;
        } else if (tries > 0) {
            ++retrying;
            u.state = i18n("Waiting to try again");
        } else {
            u.state = i18n("Waiting to upload");
        }
        running.append(u);
    }
    running += downloads;

    // ---- what finished since the last answer
    QSet<QString> observed;
    const auto completed = data.value(QStringLiteral("core/transferred")).toObject().value(QStringLiteral("transferred")).toArray();
    for (const auto &value : completed) {
        const auto t = value.toObject();
        const QString name = t.value(QStringLiteral("name")).toString();
        const QString end = t.value(QStringLiteral("completed_at")).toString();
        if (name.isEmpty() || end.isEmpty() || t.value(QStringLiteral("checked")).toBool())
            continue;
        const QString key = t.value(QStringLiteral("started_at")).toString() + QLatin1Char('\n') + end + QLatin1Char('\n') + name;
        const QString error = t.value(QStringLiteral("error")).toString();
        const QString srcFs = stripLocalBackend(t.value(QStringLiteral("srcFs")).toString());
        const bool upload = !cache.isEmpty() && srcFs.startsWith(cache);
        if (upload && error.isEmpty() && queued.contains(name) && !drive.observed.contains(key))
            continue; // the queue was read just before it finished: next time
        observed.insert(key);
        if (drive.observed.contains(key) || (firstAnswer && drive.adopted))
            continue;
        if (upload) {
            if (error.isEmpty()) {
                drive.failed.remove(name);
                drive.lastUpload = QDateTime::currentDateTime();
                record(id, PaneroActivityEntry::Uploaded, name, PaneroActivityEntry::Done, QString());
            } else {
                drive.lastError = PaneroCloudUtils::rcloneErrorSummary(error, 1);
                if (!drive.failed.contains(name)) { // once, not at every new try
                    drive.failed.insert(name);
                    record(id, PaneroActivityEntry::Uploaded, name, PaneroActivityEntry::Failed, drive.lastError);
                }
            }
            if (tracing())
                qInfo() << "Panero cloud writeback completion:" << (error.isEmpty() ? "uploaded" : "failed");
            continue;
        }
        // a download: a file opened in Panero, a viewer or another application
        const qint64 size = qint64(t.value(QStringLiteral("size")).toDouble(-1));
        const qint64 bytes = qint64(t.value(QStringLiteral("bytes")).toDouble());
        if (!t.value(QStringLiteral("dstFs")).toString().isEmpty() || !error.isEmpty() || size <= 0 || bytes < size
            || offlineRunning) {
            continue; // a move on the drive, a part of a file (a preview), or part of an offline copy
        }
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - drive.downloaded.value(name, 0) < DownloadRepeatMs)
            continue;
        drive.downloaded.insert(name, now);
        record(id, PaneroActivityEntry::Downloaded, name, PaneroActivityEntry::Done, QString());
        if (tracing())
            qInfo() << "Panero cloud download completion";
    }
    drive.observed = observed;
    // forget what no longer waits for another try
    for (auto it = drive.failed.begin(); it != drive.failed.end();) {
        if (queued.contains(*it))
            ++it;
        else
            it = drive.failed.erase(it);
    }
    for (auto it = drive.downloaded.begin(); it != drive.downloaded.end();) {
        if (QDateTime::currentMSecsSinceEpoch() - it.value() >= DownloadRepeatMs)
            it = drive.downloaded.erase(it);
        else
            ++it;
    }

    const bool changed = firstAnswer || !drive.statusAvailable || retrying != drive.retrying
        || running.size() != drive.running.size()
        || !std::equal(running.cbegin(), running.cend(), drive.running.cbegin(), [](const PaneroActivityTransfer &a, const PaneroActivityTransfer &b) {
               return a.key == b.key && a.done == b.done && a.rate == b.rate && a.state == b.state && a.total == b.total;
           });
    drive.statusAvailable = true;
    drive.retrying = retrying;
    drive.running = running;
    if (changed) {
        if (tracing())
            qInfo() << "Panero cloud writeback queue:" << queueItems.size();
        publish();
    }
}

void Transfers::publish()
{
    if (!m_started)
        return;
    const auto *cloud = PaneroCloud::instance();
    QSet<QString> present;
    for (const auto &entry : cloud->entries()) {
        if (!entry.isRclone())
            continue;
        present.insert(entry.id);
        const Drive drive = m_drives.value(entry.id);
        const bool mounted = cloud->isMounted(entry.id);

        QList<PaneroActivityTransfer> transfers = mounted ? drive.running : QList<PaneroActivityTransfer>();
        int offlineCopies = 0;
        for (auto it = m_offline.cbegin(); it != m_offline.cend(); ++it) {
            if (it->drive != entry.id)
                continue;
            ++offlineCopies;
            PaneroActivityTransfer t;
            t.key = QStringLiteral("offline:%1").arg(it.key());
            t.name = it->row.name;
            t.source = entry.id;
            t.where = entry.label;
            t.done = it->row.bytes;
            t.total = it->row.total;
            t.rate = it->row.bytesPerSecond;
            t.percent = t.total > 0 ? int(qBound<qint64>(0, 100 * t.done / t.total, 100)) : -1;
            if (it->row.state == Scanning)
                t.state = i18n("Looking for files…");
            t.cancel = it->cancel;
            transfers.prepend(t);
        }
        int uploads = 0, downloads = offlineCopies;
        qint64 left = 0;
        for (const auto &t : qAsConst(transfers)) {
            if (t.key.startsWith(QLatin1String("offline:")))
                continue;
            t.upload ? ++uploads : ++downloads;
            if (t.total > 0)
                left += qMax<qint64>(0, t.total - qMax<qint64>(0, t.done));
        }

        PaneroActivitySource s;
        s.id = entry.id;
        s.label = entry.label;
        s.icon = PaneroCloud::iconForType(entry.rcloneType);
        if (mounted)
            s.folder = cloud->mountPath(entry.id);
        if (cloud->isMounting(entry.id)) {
            s.state = PaneroActivitySource::Syncing;
            s.status = i18n("Connecting…");
        } else if (!mounted && drive.waiting > 0) {
            s.state = PaneroActivitySource::Error;
            s.status = i18np("1 file waits for upload", "%1 files wait for upload", drive.waiting);
            s.detail = i18n("Until the drive is connected, they are only on this computer.");
            s.actionText = i18n("Connect");
            const PaneroCloud::Entry again = entry;
            s.action = [again]() { PaneroCloud::instance()->mount(again); };
        } else if (offlineState(entry, &s)) {
        } else if (!mounted && offlineCopies == 0) {
            s.state = PaneroActivitySource::Offline;
            s.status = i18n("Not connected");
            s.detail = i18n("Open the drive to connect it.");
        } else if (drive.retrying > 0) {
            s.state = PaneroActivitySource::Error;
            s.status = i18np("1 upload failed", "%1 uploads failed", drive.retrying);
            s.detail = drive.lastError.isEmpty() ? i18n("Panero tries again.")
                                                 : i18nc("error, then: tries again", "%1 Panero tries again.", drive.lastError);
        } else if (uploads > 0 || downloads > 0) {
            s.state = PaneroActivitySource::Syncing;
            if (uploads > 0 && downloads > 0)
                s.status = i18np("Uploading 1 file", "Uploading %1 files", uploads) + QStringLiteral(", ")
                    + i18np("downloading 1", "downloading %1", downloads);
            else if (uploads > 0)
                s.status = i18np("Uploading 1 file", "Uploading %1 files", uploads);
            else
                s.status = i18n("Downloading");
            if (left > 0)
                s.detail = i18nc("size still to transfer", "%1 left", QLocale().formattedDataSize(left));
        } else if (!drive.statusAvailable && drive.answered) {
            s.state = PaneroActivitySource::UpToDate;
            s.status = i18n("Connected");
            s.detail = i18n("Upload status unavailable");
        } else {
            s.state = PaneroActivitySource::UpToDate;
            s.status = i18n("Up to date");
            if (drive.lastUpload.isValid())
                s.detail = i18nc("time of the last upload", "Last upload %1",
                                 QLocale().toString(drive.lastUpload.time(), QLocale::ShortFormat));
        }
        // changed here and in the cloud: both versions are there, somebody must look
        int conflicts = 0;
        for (const QString &pin : PaneroOffline::instance()->pins(entry.rcloneRemote))
            conflicts += PaneroOffline::instance()->status(entry.rcloneRemote, pin).conflicts;
        if (conflicts > 0 && s.actionText.isEmpty()) {
            s.detail = i18np("1 file was changed here and in the cloud. Both versions are kept.",
                             "%1 files were changed here and in the cloud. Both versions are kept.", conflicts);
            s.actionText = i18n("Offline Files…");
            const QString id = entry.id;
            s.action = [this, id]() {
                if (m_sink.showOffline)
                    m_sink.showOffline(id);
            };
        }
        if (m_sink.setSource)
            m_sink.setSource(s);
        if (m_sink.setTransfers)
            m_sink.setTransfers(entry.id, transfers);
        m_published.insert(entry.id);
    }
    // drives that were removed
    for (auto it = m_published.begin(); it != m_published.end();) {
        if (present.contains(*it)) {
            ++it;
            continue;
        }
        if (m_sink.setTransfers)
            m_sink.setTransfers(*it, {});
        if (m_sink.removeSource)
            m_sink.removeSource(*it);
        m_drives.remove(*it);
        m_looked.remove(*it);
        it = m_published.erase(it);
    }
}

Transfers *transfers()
{
    static auto *instance = new Transfers(PaneroCloud::instance());
    return instance;
}
} // namespace

void start(const Sink &sink)
{
    transfers()->start(sink);
}

quint64 beginOffline(const QString &remote, std::function<void()> cancel)
{
    return transfers()->begin(remote, std::move(cancel));
}

void updateOffline(quint64 id, const QList<Row> &rows)
{
    transfers()->setOffline(id, rows);
}

void endOffline(quint64 id, const Row &result)
{
    transfers()->finish(id, result);
}
} // namespace PaneroCloudTransfers

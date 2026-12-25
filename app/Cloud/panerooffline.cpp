/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerooffline.h"
#include "../Dialogs/paneromessage.h"
#include "panerocloud.h"
#include "panerocloudtransfers.h"
#include "panerocloudutils.h"
#include "panerocloudwait.h"
#include "panerorclone.h"
#include "../FileSystem/panerocloudfiles.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QProgressDialog>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>
#include <QLocale>

#include <algorithm>
#include <atomic>
#include <memory>
#include <sys/stat.h>

#include <KConfigCore/KConfigGroup>
#include <KI18n/KLocalizedString>
#include <KWidgetsAddons/KMessageBox>

namespace
{
const char GROUP_PREFIX[] = "Panero Cloud Offline ";
const int PERIODIC_MS = 10 * 60 * 1000;
const int FIRST_SYNC_DELAY_MS = 60 * 1000;
const int CHANGE_DEBOUNCE_MS = 30 * 1000;
const int MAX_WATCHED_DIRS = 300;
const qint64 OPEN_RESYNC_AFTER_MS = 2 * 60 * 1000;

QString cleanRelative(const QString &path)
{
    QString rel = QDir::cleanPath(path);
    while (rel.startsWith(QLatin1Char('/')))
        rel.remove(0, 1);
    if (rel == QLatin1String("."))
        rel.clear();
    return rel;
}

/// A pin path from the configuration: relative, without ".." components.
bool validPin(const QString &pin)
{
    if (pin.startsWith(QLatin1Char('/')) || pin.contains(QChar(0)) || pin.contains(QLatin1Char('\n')))
        return false;
    const QStringList parts = pin.split(QLatin1Char('/'));
    for (const QString &part : parts) {
        if (part == QLatin1String("..") || part == QLatin1String("."))
            return false;
    }
    return cleanRelative(pin) == pin;
}

QString cannotCompare()
{
    return i18n("This server does not say when a file was changed. Panero could miss changes, so folders of this drive cannot be "
                "kept on this device. Single files can: Make Available Offline.");
}

bool isInside(const QString &rel, const QString &pin)
{
    return pin.isEmpty() || rel == pin || rel.startsWith(pin + QLatin1Char('/'));
}

// kept beside bisync's lists: when the first run began, and the last one that went well
const char FIRST_RUN[] = "/panero-first-run";
const char GOOD_RUN[] = "/panero-good-run";
const char FIRST_LOG[] = "/panero-first-run.log";

qint64 readStamp(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed().toLongLong() : 0;
}

void writeStamp(const QString &file, qint64 ms)
{
    QFile f(file);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QByteArray::number(ms));
}
} // namespace

PaneroOffline *PaneroOffline::instance()
{
    static PaneroOffline *s_instance = nullptr;
    if (!s_instance)
        s_instance = new PaneroOffline(QCoreApplication::instance());
    return s_instance;
}

PaneroOffline::PaneroOffline(QObject *parent)
    : QObject(parent), m_config(KSharedConfig::openConfig())
{
    connect(this, &PaneroOffline::changed, this, &PaneroOffline::invalidateStates);
    m_repaintTimer = new QTimer(this);
    m_repaintTimer->setSingleShot(true);
    m_repaintTimer->setInterval(150);
    connect(m_repaintTimer, &QTimer::timeout, this, &PaneroOffline::statesUpdated);
    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &PaneroOffline::periodicSync);
    m_timer->start(PERIODIC_MS);
    const int test = qEnvironmentVariableIntValue("PANERO_TEST_FIRST_SYNC_MS"); // the window tests do not wait a minute
    QTimer::singleShot(test > 0 ? test : FIRST_SYNC_DELAY_MS, this, &PaneroOffline::periodicSync);

    m_changeTimer = new QTimer(this);
    m_changeTimer->setSingleShot(true);
    m_changeTimer->setInterval(CHANGE_DEBOUNCE_MS);
    connect(m_changeTimer, &QTimer::timeout, this, [this]() {
        const QStringList keys = m_changedKeys;
        m_changedKeys.clear();
        for (const QString &k : keys) {
            const int sep = k.indexOf(QLatin1Char('\n'));
            syncNow(k.left(sep), k.mid(sep + 1));
        }
    });
    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &dir) {
        QString remote, rel;
        bool inMirror = false;
        if (!cloudPath(dir, &remote, &rel, &inMirror) || !inMirror)
            return;
        const QString pin = pinFor(remote, rel);
        if (pin.isNull())
            return;
        const QString k = key(remote, pin);
        if (!m_changedKeys.contains(k))
            m_changedKeys << k;
        // a change while its folder is synchronised may come too late for that run: another
        // one follows (jobFinished()). What the run itself changed costs one run more.
        if (!m_process || m_current.remote != remote)
            m_changeTimer->start();
    });
    QTimer::singleShot(0, this, &PaneroOffline::watchMirrors);
}

void PaneroOffline::setConfig(KSharedConfigPtr config)
{
    m_config = config ? config : KSharedConfig::openConfig();
}

KConfigGroup PaneroOffline::group(const QString &remote) const
{
    return KConfigGroup(m_config, QLatin1String(GROUP_PREFIX) + remote);
}

QString PaneroOffline::key(const QString &remote, const QString &pin)
{
    return remote + QLatin1Char('\n') + pin;
}

PaneroOffline::Settings PaneroOffline::settings(const QString &remote) const
{
    const KConfigGroup g = group(remote);
    Settings s;
    s.keepOpened = g.readEntry("Keep Opened", s.keepOpened);
    s.cacheLimitGB = qBound(1, g.readEntry("Cache Limit GB", s.cacheLimitGB), 1000);
    s.removeOnSignOut = g.readEntry("Remove On Sign Out", s.removeOnSignOut);
    return s;
}

void PaneroOffline::setSettings(const QString &remote, const Settings &s)
{
    KConfigGroup g = group(remote);
    g.writeEntry("Keep Opened", s.keepOpened);
    g.writeEntry("Cache Limit GB", qBound(1, s.cacheLimitGB, 1000));
    g.writeEntry("Remove On Sign Out", s.removeOnSignOut);
    g.sync();
    emit changed(remote);
}

QStringList PaneroOffline::mountCacheArgs(const QString &remote) const
{
    const Settings s = settings(remote);
    return {QStringLiteral("--cache-dir"), PaneroRclone::cacheDir(remote), QStringLiteral("--vfs-cache-mode"), QStringLiteral("full"),
            QStringLiteral("--vfs-cache-max-age"), s.keepOpened ? QStringLiteral("720h") : QStringLiteral("1h"),
            QStringLiteral("--vfs-cache-max-size"), QString::number(s.cacheLimitGB) + QLatin1Char('G'),
            QStringLiteral("--vfs-cache-poll-interval"), QStringLiteral("1m")};
}

QStringList PaneroOffline::pins(const QString &remote) const
{
    QStringList list = group(remote).readEntry("Pins", QStringList());
    for (int i = list.count() - 1; i >= 0; --i) {
        if (!validPin(list.at(i)))
            list.removeAt(i);
    }
    return list;
}

QString PaneroOffline::remoteId(const QString &remote, bool create)
{
    KConfigGroup g = group(remote);
    QString id = g.readEntry("Id", QString());
    if (id.isEmpty() && create) {
        id = QString::number(QRandomGenerator::system()->generate64(), 16) + QString::number(QRandomGenerator::system()->generate64(), 16);
        g.writeEntry("Id", id);
        g.sync();
    }
    return id;
}

bool PaneroOffline::mirrorBelongsTo(const QString &remote)
{
    const QString id = remoteId(remote, false);
    if (id.isEmpty())
        return false;
    QFile f(mirrorRoot(remote) + QLatin1Char('/') + PaneroBisync::idFile());
    return f.open(QIODevice::ReadOnly) && QString::fromLatin1(f.readAll()).trimmed() == id;
}

bool PaneroOffline::claimMirror(const QString &remote, QString *error)
{
    const QString root = mirrorRoot(remote);
    const QString id = remoteId(remote, true);
    QDir dir(root);
    if (dir.exists() && !mirrorBelongsTo(remote) && !dir.isEmpty()) {
        if (error)
            *error = i18n("The folder %1 already exists from an earlier sign-in or another program. Move or delete it first, so its "
                          "files are not mixed with this cloud drive.",
                          root);
        return false;
    }
    if (!QDir().mkpath(root)) {
        if (error)
            *error = i18n("Could not create the folder %1.", root);
        return false;
    }
    QFile f(root + QLatin1Char('/') + PaneroBisync::idFile());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = i18n("Could not write %1.", f.fileName());
        return false;
    }
    f.write(id.toLatin1() + '\n');
    return true;
}

QString PaneroOffline::backupDir(const QString &remote)
{
    return QDir::homePath() + QLatin1String("/Cloud Offline/.panero-backup/") + PaneroCloudUtils::safeFileName(remote) + QLatin1Char('/')
        + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
}

QString PaneroOffline::workdir(const QString &remote, const QString &pin)
{
    return PaneroRclone::cacheDir(remote) + QLatin1String("/bisync/")
        + QString::fromLatin1(QCryptographicHash::hash(pin.toUtf8(), QCryptographicHash::Sha1).toHex());
}

QStringList PaneroOffline::syncedPins(const QString &remote) const
{
    QStringList synced;
    for (const QString &p : pins(remote)) {
        if (isSynced(remote, p))
            synced << p;
    }
    return synced;
}

bool PaneroOffline::isSynced(const QString &remote, const QString &pin) const
{
    return group(remote).readEntry("Synced Pins", QStringList()).contains(pin);
}

void PaneroOffline::pruneRemotes(const QStringList &existing)
{
    const QStringList groups = m_config->groupList();
    for (const QString &g : groups) {
        if (!g.startsWith(QLatin1String(GROUP_PREFIX)))
            continue;
        const QString remote = g.mid(int(qstrlen(GROUP_PREFIX)));
        if (existing.contains(remote) || isBusy(remote))
            continue;
        // the remote was deleted (e.g. in a terminal): its pins and bisync
        // state must not be reused by a new remote of the same name
        m_config->deleteGroup(g);
        QDir(PaneroRclone::cacheDir(remote) + QLatin1String("/bisync")).removeRecursively();
    }
    m_config->sync();
}

void PaneroOffline::setPins(const QString &remote, const QStringList &pins)
{
    KConfigGroup g = group(remote);
    g.writeEntry("Pins", pins);
    g.sync();
    watchMirrors();
    emit changed(remote);
}

QString PaneroOffline::mirrorRoot(const QString &remote)
{
    return QDir::homePath() + QLatin1String("/Cloud Offline/") + PaneroCloudUtils::safeFileName(remote);
}

QString PaneroOffline::mirrorPath(const QString &remote, const QString &relativePath)
{
    const QString rel = cleanRelative(relativePath);
    return rel.isEmpty() ? mirrorRoot(remote) : mirrorRoot(remote) + QLatin1Char('/') + rel;
}

QString PaneroOffline::pinFor(const QString &remote, const QString &relativePath) const
{
    const QString rel = cleanRelative(relativePath);
    const QStringList list = pins(remote);
    for (const QString &p : list) {
        if (isInside(rel, p))
            return p.isNull() ? QStringLiteral("") : p;
    }
    return QString();
}

bool PaneroOffline::isPinned(const QString &remote, const QString &relativePath) const
{
    return !pinFor(remote, relativePath).isNull();
}

bool PaneroOffline::cloudPath(const QString &localPath, QString *remote, QString *relativePath, bool *inMirror) const
{
    const QString path = QDir::cleanPath(localPath);
    const QHash<QString, QString> mounts = PaneroCloud::instance()->mountDirs();
    for (auto it = mounts.constBegin(); it != mounts.constEnd(); ++it) {
        if (path == it.value() || path.startsWith(it.value() + QLatin1Char('/'))) {
            *remote = it.key();
            *relativePath = cleanRelative(path.mid(it.value().length()));
            if (inMirror)
                *inMirror = false;
            return true;
        }
    }
    const QString base = QDir::homePath() + QLatin1String("/Cloud Offline/");
    if (path.startsWith(base)) {
        const QString rest = path.mid(base.length());
        const int slash = rest.indexOf(QLatin1Char('/'));
        const QString r = slash < 0 ? rest : rest.left(slash);
        const QStringList remotes = PaneroCloud::instance()->remoteNames();
        for (const QString &name : remotes) {
            if (PaneroCloudUtils::safeFileName(name) == r && const_cast<PaneroOffline *>(this)->mirrorBelongsTo(name)) {
                *remote = name;
                *relativePath = slash < 0 ? QString() : cleanRelative(rest.mid(slash + 1));
                if (inMirror)
                    *inMirror = true;
                return true;
            }
        }
    }
    return false;
}

void PaneroOffline::invalidateStates()
{
    m_stateCache.clear();
    // folder badges stay visible until they are recomputed (no flicker)
    for (auto it = m_folderStates.begin(); it != m_folderStates.end(); ++it)
        it->second = 0;
    if (m_repaintTimer && !m_repaintTimer->isActive())
        m_repaintTimer->start(); // repaint: badges are asked for again
}

PaneroOffline::State PaneroOffline::folderState(const QString &localPath, const QString &remote, const QString &rel) const
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const auto known = m_folderStates.constFind(localPath);
    // files opened in other programs are cached without a signal: recheck
    // now and then (stops at the first file that is not cached)
    const bool fresh = known != m_folderStates.constEnd() && now - known->second < 20000;
    if (!fresh && !m_folderPending.contains(localPath)) {
        static QThreadPool *pool = nullptr;
        if (!pool) {
            pool = new QThreadPool;
            pool->setMaxThreadCount(2);
        }
        if (m_folderPending.size() < 200) {
            m_folderPending.insert(localPath);
            const QString cacheFolder = PaneroCloudUtils::vfsCacheFile(PaneroRclone::cacheDir(remote), cacheSub(remote), rel);
            auto *self = const_cast<PaneroOffline *>(this);
            QtConcurrent::run(pool, [self, localPath, cacheFolder]() {
                const PaneroCloudUtils::FolderCache c = PaneroCloudUtils::folderCacheState(localPath, cacheFolder);
                const State s = c == PaneroCloudUtils::FolderCache::Complete ? State::Available : State::OnlineOnly;
                QMetaObject::invokeMethod(self, [self, localPath, s]() {
                    self->m_folderPending.remove(localPath);
                    const auto old = self->m_folderStates.constFind(localPath);
                    const bool changedState = old == self->m_folderStates.constEnd() ? s != State::OnlineOnly : old->first != s;
                    if (self->m_folderStates.size() > 5000)
                        self->m_folderStates.clear();
                    self->m_folderStates.insert(localPath, qMakePair(s, QDateTime::currentMSecsSinceEpoch()));
                    if (changedState) {
                        self->m_stateCache.remove(localPath);
                        if (!self->m_repaintTimer->isActive())
                            self->m_repaintTimer->start();
                    }
                }, Qt::QueuedConnection);
            });
        }
    }
    return known != m_folderStates.constEnd() ? known->first : State::OnlineOnly;
}

PaneroOffline::State PaneroOffline::state(const QString &localPath, qint64 size, bool isDir) const
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const auto cached = m_stateCache.constFind(localPath);
    if (cached != m_stateCache.constEnd() && now - cached->second < 3000)
        return cached->first;
    const State s = computeState(localPath, size, isDir);
    if (m_stateCache.size() > 5000)
        m_stateCache.clear();
    m_stateCache.insert(localPath, qMakePair(s, now));
    return s;
}

PaneroOffline::State PaneroOffline::computeState(const QString &localPath, qint64 size, bool isDir) const
{
    QString remote, rel;
    bool inMirror = false;
    if (!cloudPath(localPath, &remote, &rel, &inMirror))
        return State::NotCloud;
    if (inMirror)
        return isPinned(remote, rel) ? State::Pinned : State::NotCloud;
    if (rel.isEmpty())
        return State::NotCloud; // the drive itself
    if (isPinned(remote, rel))
        return State::Pinned;
    if (isDir)
        return folderState(localPath, remote, rel);
    const QString cacheFile = PaneroCloudUtils::vfsCacheFile(PaneroRclone::cacheDir(remote), m_cacheSub.value(remote, remote), rel);
    return PaneroCloudUtils::isFullyCached(cacheFile, size) ? State::Available : State::OnlineOnly;
}

void PaneroOffline::setCacheSubPath(const QString &remote, const QString &subPath)
{
    if (subPath.isEmpty() || subPath == remote)
        m_cacheSub.remove(remote);
    else
        m_cacheSub.insert(remote, subPath);
}

QString PaneroOffline::redirect(const QString &localPath)
{
    QString remote, rel;
    bool inMirror = false;
    if (!cloudPath(localPath, &remote, &rel, &inMirror) || inMirror)
        return localPath;
    const QString pin = pinFor(remote, rel);
    if (pin.isNull())
        return localPath;
    const QString mirror = mirrorPath(remote, rel);
    const PinStatus st = status(remote, pin);
    // the local copy is opened only once its first download has completed
    if (!QFileInfo(mirror).isDir() || !isSynced(remote, pin))
        return localPath;
    if (!st.lastSync.isValid() || st.lastSync.msecsTo(QDateTime::currentDateTime()) > OPEN_RESYNC_AFTER_MS)
        syncNow(remote, pin);
    return mirror;
}

void PaneroOffline::decorate(QPixmap &icon, State state)
{
    // shared with the Windows sync folders (same states, same drawing)
    PaneroCloudFiles::decorate(icon, PaneroCloudFiles::State(int(state)));
}

namespace
{
/// Shared state of a background "make available offline" run.
struct PrefetchState {
    QMutex rowsMutex;
    QList<PaneroCloudTransfers::Row> rows;
    std::atomic<bool> cancel{false};
    std::atomic<bool> done{false};
    std::atomic<int> files{0};
    std::atomic<qint64> bytes{0};
    std::atomic<qint64> bytesDone{0};
    std::atomic<int> failed{0};
    std::atomic<bool> tooLarge{false};
};
}

void PaneroOffline::makeAvailableOffline(QWidget *parent, const QStringList &localPaths)
{
    QString remote, rel;
    QStringList paths;
    for (const QString &p : localPaths) {
        QString r;
        bool inMirror = false;
        if (cloudPath(p, &r, &rel, &inMirror) && !inMirror && !rel.isEmpty()) {
            remote = r;
            paths << p;
        }
    }
    if (paths.isEmpty())
        return;
    const Settings s = settings(remote);
    if (!s.keepOpened) {
        const auto answer = PaneroMessage::questionTwoActions(
            parent, i18n("<p>\"Keep files I open available on this device\" is off for this drive, so downloaded files are deleted "
                         "when the drive is disconnected.</p><p>Turn it on now?</p>"),
            i18n("Make Available Offline"), KGuiItem(i18n("Turn On")), KStandardGuiItem::cancel());
        if (answer != KMessageBox::PrimaryAction)
            return;
        Settings on = s;
        on.keepOpened = true;
        setSettings(remote, on);
    }
    const qint64 limit = qint64(s.cacheLimitGB) * 1024 * 1024 * 1024;
    const QString cacheRoot = PaneroRclone::cacheDir(remote);
    const QString sub = cacheSub(remote);
    const QString mountDir = PaneroCloud::instance()->mountDirs().value(remote);

    auto state = std::make_shared<PrefetchState>();
    using namespace PaneroCloudTransfers;
    const quint64 transferId = beginOffline(remote, [state]() {
        state->cancel = true;
    });

    QtConcurrent::run([state, paths, mountDir, cacheRoot, sub, limit]() {
        QStringList files;
        QList<qint64> sizes;
        const auto add = [&](const QString &f, qint64 size) {
            if (size <= 0) // empty files and Google documents (no size, cannot be cached)
                return;
            const QString rel = f.mid(mountDir.length() + 1);
            if (PaneroCloudUtils::isFullyCached(PaneroCloudUtils::vfsCacheFile(cacheRoot, sub, rel), size))
                return;
            files << f;
            sizes << size;
            state->bytes += size;
        };
        for (const QString &p : paths) {
            if (state->cancel)
                break;
            const QFileInfo fi(p);
            if (fi.isDir()) {
                QDirIterator it(p, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
                while (it.hasNext() && !state->cancel) {
                    it.next();
                    add(it.filePath(), it.fileInfo().size());
                }
            } else {
                add(p, fi.size());
            }
        }
        state->files = int(files.size());
        if (state->bytes > limit * 9 / 10) {
            state->tooLarge = true;
            state->done = true;
            return;
        }
        QList<Row> rows;
        rows.reserve(files.size());
        for (int i = 0; i < files.size(); ++i) {
            rows.append(Row{files.at(i).mid(mountDir.length() + 1),
                            WaitingDownload, 0, sizes.at(i), {}});
        }
        {
            QMutexLocker lock(&state->rowsMutex);
            state->rows = std::move(rows);
        }
        QByteArray buffer(1024 * 1024, Qt::Uninitialized);
        for (int i = 0; i < files.size() && !state->cancel; ++i) {
            {
                QMutexLocker lock(&state->rowsMutex);
                state->rows[i].state = Downloading;
            }
            QFile f(files.at(i));
            bool ok = f.open(QIODevice::ReadOnly);
            qint64 read = 0;
            while (ok && !state->cancel) {
                const qint64 n = f.read(buffer.data(), buffer.size());
                if (n < 0)
                    ok = false;
                if (n <= 0)
                    break;
                read += n;
                state->bytesDone += n;
                QMutexLocker lock(&state->rowsMutex);
                state->rows[i].bytes = read;
            }
            ok = ok && read >= sizes.at(i);
            if (!ok && !state->cancel)
                ++state->failed;
            {
                QMutexLocker lock(&state->rowsMutex);
                state->rows[i].state = ok ? AvailableOffline : state->cancel ? Canceled : Failed;
            }
        }
        state->done = true;
    });

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this, timer, state, remote, limit, transferId]() {
        if (state->files > 0 && !state->done) {
            QList<Row> rows;
            {
                QMutexLocker lock(&state->rowsMutex);
                rows = state->rows;
            }
            rows.prepend(Row{i18np("Make Available Offline (%1 file)", "Make Available Offline (%1 files)", int(state->files)),
                             Downloading, state->bytesDone, state->bytes, {}});
            updateOffline(transferId, rows);
        }
        if (!state->done)
            return;
        timer->stop();
        timer->deleteLater();
        invalidateStates();
        emit changed(remote);
        const PaneroCloudTransfers::State result =
            state->cancel ? Canceled : state->tooLarge || state->failed > 0 ? Failed : AvailableOffline;
        QString details;
        if (state->tooLarge)
            details = i18n("The files need %1. Increase the offline cache limit (%2) or choose fewer files.",
                           QLocale().formattedDataSize(state->bytes), QLocale().formattedDataSize(limit));
        else if (state->failed > 0)
            details = i18np("1 file could not be downloaded.", "%1 files could not be downloaded.", int(state->failed));
        endOffline(transferId, Row{i18np("Make Available Offline (%1 file)", "Make Available Offline (%1 files)", int(state->files)),
                                   result, state->bytesDone, state->bytes, details});
    });
    timer->start(200);
}

QString PaneroOffline::freeUpCache(const QStringList &localPaths, qint64 *freedBytes)
{
    struct Cached {
        QString file, meta;
        QString inDrive; ///< its path in the connected drive
    };
    QList<Cached> cached;
    QHash<QString, QString> drives; // cache folder → mount folder
    QString lastRemote;
    for (const QString &p : localPaths) {
        QString remote, rel;
        bool inMirror = false;
        if (!cloudPath(p, &remote, &rel, &inMirror) || inMirror || rel.isEmpty())
            continue;
        lastRemote = remote;
        const QString cacheRoot = PaneroRclone::cacheDir(remote);
        const QString sub = cacheSub(remote);
        const QString data = PaneroCloudUtils::vfsCacheFile(cacheRoot, sub, rel);
        if (data.isEmpty())
            continue;
        const QString path = QDir::cleanPath(p);
        drives.insert(cacheRoot, path.left(path.length() - rel.length()));
        const auto add = [&](const QString &file) {
            cached << Cached{file, cacheRoot + QLatin1String("/vfsMeta/") + file.mid(cacheRoot.length() + 5), path + file.mid(data.length())};
        };
        if (QFileInfo(data).isDir()) {
            QDirIterator it(data, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext())
                add(it.next());
        } else if (QFileInfo::exists(data)) {
            add(data);
        }
    }

    // while a program has a file open, rclone goes on using its cache file even when that is
    // removed: what the program saves later would be nowhere
    QSet<QString> open;
    if (!cached.isEmpty()) {
        PaneroCloudWait::inWorker(QApplication::activeWindow(), i18n("Looking for open files…"), [&open, cached, drives]() {
            for (int tries = 0;; ++tries) {
                QSet<QString> held, used;
                for (auto it = drives.constBegin(); it != drives.constEnd(); ++it) {
                    held += PaneroCloudUtils::openFiles(it.key(), "rclone");
                    used += PaneroCloudUtils::openFiles(it.value());
                }
                open.clear();
                bool wait = false;
                for (const Cached &c : cached) {
                    if (held.contains(QFileInfo(c.file).canonicalFilePath())) {
                        open << c.file;
                        wait = wait || !used.contains(c.inDrive);
                    }
                }
                // no program is seen with it: rclone lets go of a file it has just downloaded
                // after 5 seconds (or it is a program Panero cannot look into)
                if (!wait || tries >= 26)
                    return;
                QThread::msleep(250);
            }
        });
    }

    qint64 freed = 0;
    int removed = 0, skippedDirty = 0, skippedOpen = 0;
    for (const Cached &c : qAsConst(cached)) {
        if (PaneroCloudUtils::isDirtyMeta(c.meta)) {
            ++skippedDirty; // not uploaded yet: never delete
            continue;
        }
        if (open.contains(c.file)) {
            ++skippedOpen;
            continue;
        }
        struct stat st;
        const qint64 used = ::stat(QFile::encodeName(c.file).constData(), &st) == 0 ? qint64(st.st_blocks) * 512 : 0;
        // rclone notices the removal and downloads the file again when needed
        if (QFile::remove(c.file)) {
            QFile::remove(c.meta);
            freed += used;
            ++removed;
        }
    }
    invalidateStates();
    if (!lastRemote.isEmpty())
        emit changed(lastRemote);
    if (freedBytes)
        *freedBytes = freed;
    QString summary = removed == 0 ? (cached.isEmpty() ? i18n("Nothing of this was stored on this device.") : i18n("Nothing was removed."))
                                   : i18np("Removed the local copy of 1 file (%2).", "Removed the local copies of %1 files (%2).", removed,
                                           QLocale().formattedDataSize(freed));
    if (skippedDirty)
        summary += QLatin1Char(' ') + i18np("1 file was kept because it has not been uploaded yet.",
                                            "%1 files were kept because they have not been uploaded yet.", skippedDirty);
    if (skippedOpen)
        summary += QLatin1Char(' ') + i18np("1 file was kept because a program has it open.",
                                            "%1 files were kept because programs have them open.", skippedOpen);
    return summary;
}

bool PaneroOffline::pin(const QString &remote, const QString &relativePath, QString *error)
{
    const QString rel = cleanRelative(relativePath);
    if (!validPin(rel)) {
        if (error)
            *error = i18n("This folder cannot be kept on this device.");
        return false;
    }
    if (compareFor(remote) == PaneroBisync::Compare::Unknown) {
        QByteArray out;
        PaneroRclone::run({QStringLiteral("backend"), QStringLiteral("features"), remote + QLatin1Char(':')}, &out, nullptr, 20000);
        const PaneroBisync::Compare compare = PaneroBisync::compareFromFeatures(out);
        if (compare == PaneroBisync::Compare::Unknown) {
            if (error)
                *error = i18n("The drive cannot be reached now. Try again later.");
            return false;
        }
        group(remote).writeEntry("Compare", int(compare));
    }
    if (compareFor(remote) == PaneroBisync::Compare::Nothing) {
        if (error)
            *error = cannotCompare();
        return false;
    }
    if (!claimMirror(remote, error))
        return false;
    QStringList list = pins(remote);
    for (const QString &p : qAsConst(list)) {
        if (isInside(rel, p)) {
            if (error)
                *error = i18n("This folder is already kept on this device.");
            return false;
        }
    }
    // a new pin replaces pins inside it
    for (int i = list.count() - 1; i >= 0; --i) {
        if (isInside(list.at(i), rel))
            list.removeAt(i);
    }
    const QDir target(mirrorPath(remote, rel));
    if (target.exists() && !target.isEmpty()) {
        // the first synchronisation copies the cloud over the local folder
        if (error)
            *error = i18n("The folder %1 is not empty. Move its files away first.", target.absolutePath());
        return false;
    }
    if (!QDir().mkpath(mirrorPath(remote, rel))) {
        if (error)
            *error = i18n("Could not create the folder %1.", mirrorPath(remote, rel));
        return false;
    }
    list << rel;
    KConfigGroup g = group(remote);
    QStringList synced = g.readEntry("Synced Pins", QStringList());
    synced.removeAll(rel);
    g.writeEntry("Synced Pins", synced);
    setPins(remote, list);
    syncNow(remote, rel);
    return true;
}

PaneroBisync::Mirror PaneroOffline::mirror(const QString &remote, const QString &pin) const
{
    const QString lists = workdir(remote, pin);
    PaneroBisync::Mirror m;
    m.path = mirrorPath(remote, pin);
    m.goodRun = readStamp(lists + QLatin1String(GOOD_RUN));
    m.firstRun = readStamp(lists + QLatin1String(FIRST_RUN));
    m.firstLog = lists + QLatin1String(FIRST_LOG);
    m.lists = lists;
    return m;
}

PaneroBisync::Released PaneroOffline::deleteMirror(QWidget *parent, const QString &remote, const QString &pin, bool inCloud)
{
    PaneroBisync::Released released;
    PaneroBisync::Mirror m = mirror(remote, pin);
    if (!inCloud)
        m.goodRun = m.firstRun = 0; // the cloud has nothing of it any more
    if (!QFileInfo::exists(m.path))
        return released;
    const QString root = QFileInfo(mirrorRoot(remote)).canonicalFilePath();
    const QString canonical = QFileInfo(m.path).canonicalFilePath();
    if (!mirrorBelongsTo(remote) || root.isEmpty() || canonical.isEmpty()
        || (canonical != root && !canonical.startsWith(root + QLatin1Char('/')))) {
        released.error = i18n("The local copy is not where Panero expects it, or belongs to another drive; it was not deleted.");
        return released;
    }
    m.path = canonical;
    // the whole drive is kept: Panero's own marker is no file of the user
    if (canonical == root)
        QFile::remove(root + QLatin1Char('/') + PaneroBisync::idFile());
    PaneroCloudWait::inWorker(parent, i18n("Removing the local copy…"), [&released, m]() { released = PaneroBisync::release(m); });
    // remove now empty parent folders up to ~/Cloud Offline
    QDir up = QFileInfo(canonical).dir();
    const QString base = QDir::homePath() + QLatin1String("/Cloud Offline");
    while (up.absolutePath().startsWith(base) && up.absolutePath() != base && up.isEmpty()) {
        const QString name = up.dirName();
        if (!up.cdUp() || !up.rmdir(name))
            break;
    }
    return released;
}

void PaneroOffline::removeEmptyMirrorRoot(const QString &remote)
{
    QDir mirrorDir(mirrorRoot(remote));
    if (mirrorDir.exists() && mirrorBelongsTo(remote)
        && mirrorDir.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot) == QStringList{PaneroBisync::idFile()}) {
        mirrorDir.remove(PaneroBisync::idFile());
        QDir().rmdir(mirrorDir.path());
    }
    QDir().rmdir(QDir::homePath() + QLatin1String("/Cloud Offline")); // only when it is empty
}

void PaneroOffline::stopJobs(const QString &remote, const QString &pin)
{
    for (int i = m_queue.count() - 1; i >= 0; --i) {
        if (m_queue.at(i).remote == remote && (pin.isNull() || m_queue.at(i).pin == pin))
            m_queue.removeAt(i);
    }
    if (m_process && m_current.remote == remote && (pin.isNull() || m_current.pin == pin)) {
        m_process->disconnect(this);
        m_process->terminate(); // rclone removes its part files and its lock
        if (!m_process->waitForFinished(10000)) {
            m_process->kill();
            m_process->waitForFinished(1000);
        }
        m_process->deleteLater();
        m_process = nullptr;
        m_status[key(m_current.remote, m_current.pin)].syncing = false;
    }
}

void PaneroOffline::shutdown()
{
    m_timer->stop();
    m_changeTimer->stop();
    m_changedKeys.clear();
    m_queue.clear();
    if (m_process)
        stopJobs(m_current.remote, m_current.pin);
}

void PaneroOffline::forgetPin(const QString &remote, const QString &pin)
{
    QStringList list = pins(remote);
    list.removeAll(pin);
    KConfigGroup g = group(remote);
    QStringList synced = g.readEntry("Synced Pins", QStringList());
    synced.removeAll(pin);
    g.writeEntry("Synced Pins", synced);
    setPins(remote, list);
    m_status.remove(key(remote, pin));
    // bisync's lists too, so a later pin starts with a fresh --resync
    QDir(workdir(remote, pin)).removeRecursively();
}

bool PaneroOffline::unpin(QWidget *parent, const QString &remote, const QString &relativePath)
{
    const QString rel = cleanRelative(relativePath);
    if (!pins(remote).contains(rel))
        return false;
    // a first download has nothing to upload: it is only stopped
    if (isSynced(remote, rel)) {
        QString error;
        const Upload upload = uploadChanges(parent, i18n("Uploading changes of the local copy…"), remote, {rel}, &error);
        if (upload == Upload::Cancelled || !pins(remote).contains(rel))
            return false;
        if (upload == Upload::Failed) {
            const auto answer = PaneroMessage::warningTwoActions(
                parent,
                i18n("<p>The local copy could not be synchronized:</p><p>%1</p><p>Changes made on this device may not be in the cloud "
                     "yet. Stop keeping the folder anyway? Files that are not known to be in the cloud go to the Trash.</p>",
                     error.toHtmlEscaped()),
                i18n("Free Up Space"), KGuiItem(i18n("Stop Keeping"), QStringLiteral("edit-delete")), KStandardGuiItem::cancel());
            if (answer != KMessageBox::PrimaryAction)
                return false;
        }
    }
    return dropPin(parent, remote, rel, true);
}

bool PaneroOffline::stopKeeping(QWidget *parent, const QString &remote, const QString &relativePath)
{
    const QString rel = cleanRelative(relativePath);
    return pins(remote).contains(rel) && dropPin(parent, remote, rel, false);
}

bool PaneroOffline::dropPin(QWidget *parent, const QString &remote, const QString &rel, bool inCloud)
{
    // no synchronisation of this pin may start any more (also not from a timer or the
    // file watcher while a window is open)
    const QString k = key(remote, rel);
    m_blocked.insert(k);
    stopJobs(remote, rel);
    const PaneroBisync::Released released = deleteMirror(parent, remote, rel, inCloud);
    forgetPin(remote, rel);
    if (pins(remote).isEmpty())
        removeEmptyMirrorRoot(remote);
    m_blocked.remove(k);
    startNext();
    if (!released.error.isEmpty()) {
        PaneroMessage::error(parent, released.error, i18n("Free Up Space"));
        return false;
    }
    if (released.toTrash > 0)
        PaneroMessage::information(parent,
                                   i18np("1 file of the local copy is not known to be in the cloud. It is in the Trash.",
                                         "%1 files of the local copy are not known to be in the cloud. They are in the Trash.", released.toTrash),
                                   i18n("Free Up Space"));
    return true;
}

void PaneroOffline::syncNow(const QString &remote, const QString &relativePath)
{
    const QStringList list = relativePath.isNull() ? pins(remote) : QStringList{cleanRelative(relativePath)};
    for (const QString &p : list) {
        if (!pins(remote).contains(p) || m_blocked.contains(key(remote, p)) || isBusy(remote, p))
            continue;
        Job job;
        job.remote = remote;
        job.pin = p;
        job.resync = !isSynced(remote, p);
        m_queue << job;
        m_status[key(remote, p)].syncing = true;
    }
    emit changed(remote);
    startNext();
}

void PaneroOffline::queue(const Job &job)
{
    if (!pins(job.remote).contains(job.pin) || m_blocked.contains(key(job.remote, job.pin)) || isBusy(job.remote, job.pin))
        return;
    m_queue << job;
    PinStatus &st = m_status[key(job.remote, job.pin)];
    st.syncing = true;
    st.needsRepair = false;
    st.problem = PaneroBisync::Result();
    emit changed(job.remote);
    startNext();
}

void PaneroOffline::repair(const QString &remote, const QString &relativePath)
{
    Job job;
    job.remote = remote;
    job.pin = cleanRelative(relativePath);
    job.resync = true;
    job.repair = true;
    queue(job);
}

void PaneroOffline::answerDeletions(const QString &remote, const QString &relativePath, bool deleteToo)
{
    const QString p = cleanRelative(relativePath);
    const PaneroBisync::Result problem = status(remote, p).problem;
    if (problem.outcome != PaneroBisync::Outcome::ManyDeleted || isBusy(remote, p))
        return;
    if (!deleteToo) {
        repair(remote, p); // a file that is on one side only comes back on the other
        return;
    }
    const QString local = mirrorPath(remote, p);
    if (problem.deleted == 0 && problem.inCloud) {
        // everything is gone in the cloud; bisync refuses an empty folder: start anew with two
        bool trashed = mirrorBelongsTo(remote);
        if (trashed && p.isEmpty()) {
            const QStringList items = QDir(local).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
            for (const QString &item : items)
                trashed = (item == PaneroBisync::idFile() || QFile::moveToTrash(local + QLatin1Char('/') + item)) && trashed;
        } else if (trashed) {
            trashed = QFile::moveToTrash(local) && QDir().mkpath(local);
        }
        if (!trashed) {
            m_status[key(remote, p)].error = i18n("The local files could not be moved to the Trash.");
            emit changed(remote);
            return;
        }
        repair(remote, p);
        return;
    }
    if (problem.deleted == 0) {
        // everything is gone here: with one file in it the folder is not empty for bisync
        QFile keep(local + QLatin1Char('/') + PaneroBisync::keepFile());
        if (keep.open(QIODevice::WriteOnly))
            keep.write("Panero keeps this folder on a device. This file is there because the folder was empty.\n");
    }
    Job job;
    job.remote = remote;
    job.pin = p;
    job.force = true;
    queue(job);
}

PaneroBisync::Compare PaneroOffline::compareFor(const QString &remote) const
{
    return PaneroBisync::Compare(group(remote).readEntry("Compare", int(PaneroBisync::Compare::Unknown)));
}

void PaneroOffline::askFeatures()
{
    // folders kept by an earlier version: nobody asked their drive yet
    m_process = new QProcess(this);
    PaneroRclone::prepare(*m_process, {QStringLiteral("backend"), QStringLiteral("features"), m_current.remote + QLatin1Char(':')});
    const auto ended = [this](bool started) {
        const QByteArray out = started ? m_process->readAllStandardOutput() : QByteArray();
        const QString err = started ? QString::fromUtf8(m_process->readAllStandardError()) : i18n("rclone could not be started.");
        m_process->deleteLater();
        m_process = nullptr;
        const PaneroBisync::Compare compare = PaneroBisync::compareFromFeatures(out);
        if (compare == PaneroBisync::Compare::Unknown) {
            jobFinished(-1, err);
            return;
        }
        KConfigGroup g = group(m_current.remote);
        g.writeEntry("Compare", int(compare));
        g.sync();
        m_queue.prepend(m_current);
        startNext();
    };
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [ended]() { ended(true); });
    connect(m_process, &QProcess::errorOccurred, this, [this, ended](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart && m_process)
            ended(false);
    });
    m_process->start();
}

void PaneroOffline::failCurrent(const QString &error)
{
    PinStatus &st = m_status[key(m_current.remote, m_current.pin)];
    st.syncing = false;
    st.error = error;
    st.problem = PaneroBisync::Result();
    emit changed(m_current.remote);
    QTimer::singleShot(0, this, &PaneroOffline::startNext);
}

void PaneroOffline::startNext()
{
    if (m_process || m_queue.isEmpty())
        return;
    m_current = m_queue.takeFirst();
    const QString remote = m_current.remote, pin = m_current.pin;
    if (!pins(remote).contains(pin) || m_blocked.contains(key(remote, pin))) {
        m_status[key(remote, pin)].syncing = false;
        QTimer::singleShot(0, this, &PaneroOffline::startNext);
        return;
    }
    // the local copy must be inside the remote's folder below ~/Cloud Offline
    const QString mirror = mirrorPath(remote, pin);
    {
        QDir().mkpath(mirrorRoot(remote));
        const QString root = QFileInfo(mirrorRoot(remote)).canonicalFilePath();
        const QString target = QFileInfo(mirror).absoluteFilePath();
        const QString canonical = QFileInfo::exists(target) ? QFileInfo(target).canonicalFilePath() : target;
        if (root.isEmpty() || !mirrorBelongsTo(remote) || (canonical != root && !canonical.startsWith(root + QLatin1Char('/')))) {
            failCurrent(i18n("The local copy is not where Panero expects it; it was not synchronized."));
            return;
        }
    }
    // a missing local copy must never be synchronised as "everything deleted"
    if (!m_current.resync && !QFileInfo(mirror).isDir()) {
        failCurrent(i18n("The local copy is missing. Use \"Free Up Space\" and keep the folder again to download it."));
        return;
    }
    const PaneroBisync::Compare compare = compareFor(remote);
    if (compare == PaneroBisync::Compare::Unknown) {
        askFeatures();
        return;
    }
    if (compare == PaneroBisync::Compare::Nothing) {
        failCurrent(cannotCompare());
        return;
    }
    // the first run copies the cloud over the local folder: only while that
    // folder is still empty (e.g. not after a first download that broke off and
    // was then edited); otherwise use the careful repair mode
    if (m_current.resync && QDir(mirror).exists() && !QDir(mirror).isEmpty())
        m_current.repair = true;
    QDir().mkpath(mirror);

    PaneroBisync::Run run;
    run.remote = remote;
    run.pin = pin;
    run.mirror = mirror;
    run.workdir = workdir(remote, pin);
    run.compare = compare;
    run.resync = m_current.resync;
    run.repair = m_current.repair;
    run.force = m_current.force;
    if (run.repair || run.force)
        run.backup = backupDir(remote);
    if (run.repair) // beside the folder, never in it; what a first run finds here is no version of the cloud's
        run.cloudBackup = PaneroBisync::cloudBackupFolder() + QLatin1Char('/') + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"))
            + (pin.isEmpty() ? QString() : QLatin1Char('/') + pin);
    QDir().mkpath(run.workdir);
    m_current.started = QDateTime::currentMSecsSinceEpoch();
    m_current.logStart = 0;
    if (!isSynced(remote, pin)) {
        // until one run went well, the log is what says which files come from the cloud
        run.logFile = run.workdir + QLatin1String(FIRST_LOG);
        m_current.logStart = QFileInfo(run.logFile).size();
        if (!QFileInfo::exists(run.workdir + QLatin1String(FIRST_RUN)))
            writeStamp(run.workdir + QLatin1String(FIRST_RUN), m_current.started);
    }
    m_process = new QProcess(this);
    PaneroRclone::prepare(*m_process, PaneroBisync::arguments(run));
    m_process->setStandardOutputFile(QProcess::nullDevice());
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, run](int code, QProcess::ExitStatus status) {
        QString log = QString::fromUtf8(m_process->readAllStandardError());
        QFile file(run.logFile);
        if (!run.logFile.isEmpty() && file.open(QIODevice::ReadOnly) && file.seek(m_current.logStart))
            log += QString::fromUtf8(file.readAll());
        m_process->deleteLater();
        m_process = nullptr;
        jobFinished(status == QProcess::NormalExit ? code : -1, log);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart || !m_process)
            return;
        m_process->deleteLater();
        m_process = nullptr;
        jobFinished(-1, i18n("rclone could not be started."));
    });
    m_process->start();
}

void PaneroOffline::jobFinished(int exitCode, const QString &log)
{
    using PaneroBisync::Outcome;
    const Job job = m_current;
    const PaneroBisync::Result result = PaneroBisync::parse(exitCode, log);
    PinStatus &st = m_status[key(job.remote, job.pin)];
    st.syncing = false;
    st.problem = result;
    st.needsRepair = result.outcome == Outcome::NeedsRepair;
    st.conflicts += result.conflicts;
    switch (result.outcome) {
    case Outcome::Done: {
        st.lastSync = QDateTime::currentDateTime();
        st.error.clear();
        const QString lists = workdir(job.remote, job.pin);
        QDir().mkpath(lists);
        writeStamp(lists + QLatin1String(GOOD_RUN), job.started);
        if (job.resync && !isSynced(job.remote, job.pin)) {
            KConfigGroup g = group(job.remote);
            g.writeEntry("Synced Pins", g.readEntry("Synced Pins", QStringList()) << job.pin);
            g.sync();
        } else {
            QFile::remove(lists + QLatin1String(FIRST_LOG)); // this run says enough
        }
        break;
    }
    case Outcome::NeedsRepair:
        // never resync automatically: a resync can replace changed files of one side
        st.error = i18n("Synchronization stopped and needs a repair. Nothing was overwritten.");
        break;
    case Outcome::ManyDeleted:
        st.error = result.inCloud ? (result.deleted ? i18n("%1 of %2 files were deleted in the cloud. Delete them here too?", result.deleted, result.total)
                                                    : i18n("Everything was deleted in the cloud. Delete it here too?"))
                                  : (result.deleted ? i18n("%1 of %2 files were deleted here. Delete them in the cloud too?", result.deleted, result.total)
                                                    : i18n("Everything was deleted here. Delete it in the cloud too?"));
        break;
    case Outcome::CloudFolderMissing:
        st.error = i18n("The folder was renamed or removed in the cloud.");
        break;
    case Outcome::WasEmpty:
        if (!job.repair) {
            // nothing was there at the last run, so there is nothing to compare with: start anew
            repair(job.remote, job.pin);
            if (isBusy(job.remote, job.pin))
                return;
        }
        Q_FALLTHROUGH();
    case Outcome::TryAgain:
        st.error = result.error.isEmpty() ? i18n("Synchronization failed (exit code %1).", exitCode) : result.error;
        break;
    }
    // one that failed is tried again every ten minutes, not at once because of its own part files
    if (result.outcome != Outcome::Done)
        m_changedKeys.removeAll(key(job.remote, job.pin));
    watchMirrors();
    emit changed(job.remote);
    if (!m_changedKeys.isEmpty())
        m_changeTimer->start();
    startNext();
}

PaneroOffline::Upload PaneroOffline::uploadChanges(QWidget *parent, const QString &title, const QString &remote, const QStringList &which,
                                                   QString *error)
{
    PaneroCloudWait window(parent, title, QStringLiteral("paneroUploadChanges"));
    const auto waitForAll = [&]() {
        return window.until([&]() {
            return std::none_of(which.cbegin(), which.cend(), [&](const QString &p) { return isBusy(remote, p); });
        });
    };
    // a run that began before the last change does not have it: only one that began after
    // every change counts. One that downloaded something is followed by another.
    QStringList unlisted;
    for (int round = 0; round < 4; ++round) {
        if (!waitForAll())
            return Upload::Cancelled;
        for (const QString &p : which)
            syncNow(remote, p);
        if (!waitForAll())
            return Upload::Cancelled;
        QStringList errors;
        QList<PaneroBisync::Mirror> mirrors;
        for (const QString &p : which) {
            const PinStatus st = status(remote, p);
            if (!st.error.isEmpty())
                errors << (p.isEmpty() ? i18n("(whole drive)") : p) + QLatin1String(": ") + st.error;
            mirrors << mirror(remote, p);
        }
        if (!errors.isEmpty()) {
            *error = errors.join(QLatin1Char('\n'));
            return Upload::Failed;
        }
        QFuture<PaneroBisync::Changes> look = QtConcurrent::run([mirrors]() {
            PaneroBisync::Changes all;
            for (const PaneroBisync::Mirror &m : mirrors) {
                const PaneroBisync::Changes one = PaneroBisync::changes(m);
                all.changed = all.changed || one.changed;
                all.unlisted << one.unlisted;
            }
            return all;
        });
        const bool goOn = window.until([&look]() { return look.isFinished(); });
        look.waitForFinished(); // it looks at the files' notes only: a moment
        if (!goOn)
            return Upload::Cancelled;
        const PaneroBisync::Changes found = look.result();
        // (what a whole run more did not take up either, rclone cannot: release() keeps those files)
        if (!found.changed && (found.unlisted.isEmpty() || (round > 0 && found.unlisted == unlisted)))
            return Upload::Done;
        unlisted = found.unlisted;
    }
    *error = i18n("Files in it are still being changed by a program.");
    return Upload::Failed;
}

bool PaneroOffline::isBusy(const QString &remote) const
{
    const auto of = [&](const Job &job) { return job.remote == remote; };
    return (m_process && of(m_current)) || std::any_of(m_queue.cbegin(), m_queue.cend(), of);
}

bool PaneroOffline::isBusy(const QString &remote, const QString &pin) const
{
    const auto of = [&](const Job &job) { return job.remote == remote && job.pin == pin; };
    return (m_process && of(m_current)) || std::any_of(m_queue.cbegin(), m_queue.cend(), of);
}

PaneroBisync::Released PaneroOffline::forgetRemote(QWidget *parent, const QString &remote, bool deleteLocalCopies)
{
    PaneroBisync::Released all;
    const QStringList kept = pins(remote);
    for (const QString &p : kept)
        m_blocked.insert(key(remote, p));
    stopJobs(remote, QString());
    for (const QString &p : kept) {
        // only a folder that carries this remote's id (never one kept from an
        // earlier account of the same name)
        if (deleteLocalCopies) {
            const PaneroBisync::Released one = deleteMirror(parent, remote, p, true);
            all.deleted += one.deleted;
            all.toTrash += one.toTrash;
            if (!one.error.isEmpty())
                all.error = one.error;
        }
        forgetPin(remote, p);
        m_blocked.remove(key(remote, p));
    }
    if (deleteLocalCopies)
        removeEmptyMirrorRoot(remote);
    m_config->deleteGroup(QLatin1String(GROUP_PREFIX) + remote);
    m_config->sync();
    watchMirrors();
    emit changed(remote);
    startNext();
    return all;
}

bool PaneroOffline::hasTimes(const QString &remote) const
{
    return compareFor(remote) != PaneroBisync::Compare::Checksums;
}

void PaneroOffline::conflictsSeen(const QString &remote)
{
    bool any = false;
    for (const QString &p : pins(remote)) {
        auto it = m_status.find(key(remote, p));
        if (it != m_status.end() && it->conflicts > 0) {
            it->conflicts = 0;
            any = true;
        }
    }
    if (any)
        emit changed(remote);
}

PaneroOffline::PinStatus PaneroOffline::status(const QString &remote, const QString &relativePath) const
{
    return m_status.value(key(remote, cleanRelative(relativePath)));
}

void PaneroOffline::periodicSync()
{
    const QStringList remotes = PaneroCloud::instance()->remoteNames();
    for (const QString &r : remotes) {
        if (!pins(r).isEmpty())
            syncNow(r);
    }
}

void PaneroOffline::watchMirrors()
{
    if (!m_watcher->directories().isEmpty())
        m_watcher->removePaths(m_watcher->directories());
    QStringList dirs;
    const QStringList remotes = PaneroCloud::instance()->remoteNames();
    for (const QString &r : remotes) {
        for (const QString &p : pins(r)) {
            const QString root = mirrorPath(r, p);
            if (!QFileInfo(root).isDir())
                continue;
            dirs << root;
            QDirIterator it(root, QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
            while (it.hasNext() && dirs.count() < MAX_WATCHED_DIRS)
                dirs << it.next();
        }
    }
    if (!dirs.isEmpty())
        m_watcher->addPaths(dirs);
}

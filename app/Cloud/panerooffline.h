/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROOFFLINE_H
#define PANEROOFFLINE_H

#include <QDateTime>
#include <QHash>
#include <QSet>
#include <QObject>
#include <QPixmap>
#include <QString>
#include <QStringList>

#include <KConfigCore/KSharedConfig>

#include "panerobisync.h"

#include <functional>

class QProcess;
class QTimer;
class QWidget;
class QFileSystemWatcher;

/**
 * Offline files for cloud drives, in the style of OneDrive's "Files On-Demand"
 * (dev/CLOUD-SECURITY-AUDIT.md R10):
 *
 * - Online-only: listed through the mount, downloaded only when opened.
 * - Available on this device: files opened once stay in the remote's VFS
 *   cache (when "Keep opened files" is on), within a size limit.
 * - Always keep on this device: a pinned folder is kept as a local copy in
 *   ~/Cloud Offline/<remote>/<path>, synchronised both ways with
 *   `rclone bisync`; it works offline, and Panero opens the local copy when
 *   the pinned folder is opened inside the cloud drive.
 *
 * Per-remote settings and pins are stored in panerorc,
 * group "[Panero Cloud Offline <remote>]".
 */
class PaneroOffline : public QObject
{
    Q_OBJECT
public:
    struct Settings {
        bool keepOpened = true;      ///< keep opened files in the cache (30 days)
        int cacheLimitGB = 10;       ///< VFS cache size limit
        bool removeOnSignOut = true; ///< delete local copies when the cloud is removed
    };
    enum class State { NotCloud, OnlineOnly, Available, Pinned };
    struct PinStatus {
        QDateTime lastSync;
        QString error;
        bool syncing = false;
        int conflicts = 0;
        bool needsRepair = false; ///< bisync lost its state: repair() must be chosen by the user
        /// what the user has to decide (PaneroOfflineProblem): Done when nothing
        PaneroBisync::Result problem;
        bool needsAnswer() const
        {
            return problem.outcome == PaneroBisync::Outcome::NeedsRepair || problem.outcome == PaneroBisync::Outcome::ManyDeleted
                || problem.outcome == PaneroBisync::Outcome::CloudFolderMissing;
        }
    };

    static PaneroOffline *instance();
    void setConfig(KSharedConfigPtr config);

    Settings settings(const QString &remote) const;
    void setSettings(const QString &remote, const Settings &settings);
    /// rclone mount options for the remote's cache, from its settings.
    QStringList mountCacheArgs(const QString &remote) const;

    QStringList pins(const QString &remote) const;
    /// ~/Cloud Offline/<remote>
    static QString mirrorRoot(const QString &remote);
    static QString mirrorPath(const QString &remote, const QString &relativePath);
    /// True when @p relativePath is a pinned folder or inside one.
    bool isPinned(const QString &remote, const QString &relativePath) const;
    /// The pinned folder that contains @p relativePath (or empty).
    QString pinFor(const QString &remote, const QString &relativePath) const;

    /// Badge state of a local path (inside a mount or a local copy).
    State state(const QString &localPath, qint64 size, bool isDir) const;
    /// Forgets cached badge states (after offline/cache changes).
    void invalidateStates();
    /// A path inside a pinned folder of a mounted cloud -> its local copy
    /// (when the copy exists); any other path is returned unchanged.
    QString redirect(const QString &localPath);
    /// Paints the state badge onto @p icon.
    static void decorate(QPixmap &icon, State state);

    /// Downloads files (folders: everything inside) into the drive's cache in
    /// the background, with a progress window; they stay available like files
    /// opened once. Several calls queue up.
    void makeAvailableOffline(QWidget *parent, const QStringList &localPaths);
    /// Removes the cached copies of files (folders: everything inside) that
    /// are not open in a program and have no pending upload. Returns a summary for the user.
    QString freeUpCache(const QStringList &localPaths, qint64 *freedBytes = nullptr);

    /// Pins a folder and starts its first synchronisation.
    bool pin(const QString &remote, const QString &relativePath, QString *error = nullptr);
    /// Uploads the changes of the local copy, then deletes it: only files that the cloud
    /// is known to have; anything else goes to the Trash. A first download that still runs
    /// is stopped. Can be cancelled (the folder stays kept).
    bool unpin(QWidget *parent, const QString &remote, const QString &relativePath);
    /// The same without uploading: the folder is gone in the cloud. The copy goes to the Trash.
    bool stopKeeping(QWidget *parent, const QString &remote, const QString &relativePath);
    /// Queues a synchronisation of one pin (or all pins of the remote).
    void syncNow(const QString &remote, const QString &relativePath = QString());
    /// After bisync lost its state: a careful resync. The newer file wins; what it
    /// replaces is kept in a backup folder, here and in the drive.
    void repair(const QString &remote, const QString &relativePath);
    /// More than half of a folder was deleted on one side (PinStatus::problem): deletes
    /// it on the other side too, or brings it back.
    void answerDeletions(const QString &remote, const QString &relativePath, bool deleteToo);
    /// The drive says when a file was changed ("the newer one stays" needs that).
    bool hasTimes(const QString &remote) const;
    /// The user was told about the conflicts so far (PinStatus::conflicts).
    void conflictsSeen(const QString &remote);
    /// ~/Cloud Offline/.panero-backup/<remote>/<time> (repair backups).
    static QString backupDir(const QString &remote);
    enum class Upload { Done, Failed, Cancelled };
    /// Brings every change of the local copies into the cloud and waits for it, with a
    /// window that says so. Done: nothing changed since the last run began.
    Upload uploadChanges(QWidget *parent, const QString &title, const QString &remote, const QStringList &pins, QString *error);
    /// Pins whose first download is over: only these can have changes of this device.
    QStringList syncedPins(const QString &remote) const;
    /// Removes pins, settings and, with @p deleteLocalCopies, the local copies of a remote as
    /// unpin() does. Returns what of them went to the Trash or stayed.
    PaneroBisync::Released forgetRemote(QWidget *parent, const QString &remote, bool deleteLocalCopies);
    /// Ends a running synchronisation cleanly (Panero quits); a killed one leaves part files.
    void shutdown();
    PinStatus status(const QString &remote, const QString &relativePath) const;
    bool isBusy(const QString &remote) const;

    /// The remote's folder inside its VFS cache (default: the remote name).
    void setCacheSubPath(const QString &remote, const QString &subPath);

    /// Forgets settings and bisync state of remotes that no longer exist
    /// (call only with the result of a successful listing).
    void pruneRemotes(const QStringList &existing);

    /// Remote and path inside it for a local path in a mount or local copy.
    bool cloudPath(const QString &localPath, QString *remote, QString *relativePath, bool *inMirror = nullptr) const;

signals:
    void changed(const QString &remote);
    /// Badges of folders were computed in the background: repaint.
    void statesUpdated();

private:
    explicit PaneroOffline(QObject *parent = nullptr);
    struct Job {
        QString remote;
        QString pin;
        bool resync = false;
        bool repair = false;
        bool force = false;
        qint64 started = 0;
        qint64 logStart = 0; ///< where this run's part of the log begins
    };
    KConfigGroup group(const QString &remote) const;
    void setPins(const QString &remote, const QStringList &pins);
    void startNext();
    void jobFinished(int exitCode, const QString &log);
    void queue(const Job &job);
    void askFeatures(); ///< how changes are recognised on the drive, before its first run
    PaneroBisync::Compare compareFor(const QString &remote) const;
    void failCurrent(const QString &error);
    void stopJobs(const QString &remote, const QString &pin); ///< a null pin: all of the remote
    bool isBusy(const QString &remote, const QString &pin) const;
    /// The pin had a synchronisation that went well.
    bool isSynced(const QString &remote, const QString &pin) const;
    PaneroBisync::Mirror mirror(const QString &remote, const QString &pin) const;
    void forgetPin(const QString &remote, const QString &pin);
    bool dropPin(QWidget *parent, const QString &remote, const QString &pin, bool inCloud);
    void periodicSync();
    void watchMirrors();
    static QString key(const QString &remote, const QString &pin);
    PaneroBisync::Released deleteMirror(QWidget *parent, const QString &remote, const QString &pin, bool inCloud);
    void removeEmptyMirrorRoot(const QString &remote);
    /// Random id of the remote (created on first use); the local copies carry
    /// it in <mirror root>/.panero-cloud-id, so a later account with the same
    /// name never synchronises with an earlier account's folder.
    QString remoteId(const QString &remote, bool create);
    bool mirrorBelongsTo(const QString &remote);
    bool claimMirror(const QString &remote, QString *error);
    static QString workdir(const QString &remote, const QString &pin);
    QString cacheSub(const QString &remote) const { return m_cacheSub.value(remote, remote); }
    State computeState(const QString &localPath, qint64 size, bool isDir) const;
    /// Folder badge: last known state; (re)computed in the background.
    State folderState(const QString &localPath, const QString &remote, const QString &rel) const;

    KSharedConfigPtr m_config;
    QList<Job> m_queue;
    QProcess *m_process = nullptr;
    Job m_current;
    QHash<QString, PinStatus> m_status;
    QTimer *m_timer = nullptr;
    QTimer *m_changeTimer = nullptr;
    QFileSystemWatcher *m_watcher = nullptr;
    QStringList m_changedKeys;
    QHash<QString, QString> m_cacheSub;
    QSet<QString> m_blocked; ///< pins being freed: never synchronised
    /// badge states of recently painted items (path -> state, time): the
    /// panel asks on every repaint
    mutable QHash<QString, QPair<State, qint64>> m_stateCache;
    /// folder badges (path -> state, time computed); computed in a worker
    mutable QHash<QString, QPair<State, qint64>> m_folderStates;
    mutable QSet<QString> m_folderPending;
    QTimer *m_repaintTimer = nullptr;
};

#endif // PANEROOFFLINE_H

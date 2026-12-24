/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROACTIVITY_H
#define PANEROACTIVITY_H

#include <QDateTime>
#include <QHash>
#include <QIcon>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QUrl>

#include <functional>

class KJob;
class KrJob;

/// One finished operation in the Activity history (D-046 C1/D1, D-048).
struct PaneroActivityEntry {
    /// Changed and Created: a tool changed a file in place or wrote a new one (Panero PDF's pages).
    enum Action { Trashed, Deleted, Copied, Moved, Linked, Renamed, Compressed, Extracted, Downloaded, Uploaded, Changed, Created };
    Action action = Copied;
    QString name;     ///< the item ("IMG_2041.jpg") or "3 items"
    QString where;    ///< "to Documents", "in Projects", "to OneDrive › Photos"
    QString source;   ///< "files", or a cloud drive's id ("rclone:OneDrive")
    QDateTime when;
    QUrl show;        ///< what Show opens (the item, or the folder it is in); empty: none
    bool folder = false;
    bool multiple = false; ///< several items
    enum Result { Done, Failed, Canceled };
    Result result = Done;
    QString detail;   ///< the error, or the old name of a renamed item
};

/// One running operation: a file job, a cloud upload or download, an offline copy.
struct PaneroActivityTransfer {
    QString key;      ///< stable while it runs ("job:…", "upload:<drive>/<name>", "offline:3")
    QString name;     ///< "Copying 3 items to Documents", "IMG_2041.jpg"
    QString source;   ///< "files", or a cloud drive's id
    QString state;    ///< "Waiting to upload", "Paused", "Queued"; empty while it runs
    QString where;    ///< "OneDrive › Photos" (cloud), empty for file jobs (in the name)
    QString paths;    ///< file jobs: the whole folders for the tooltip ("From: …\nTo: …")
    QString current;  ///< what it works on now ("big/part-3.bin" while packing), empty if unknown
    qint64 done = -1; ///< bytes; -1 unknown
    qint64 total = -1;
    qint64 rate = 0;  ///< bytes per second
    int percent = -1; ///< -1 unknown
    qint64 filesDone = -1;  ///< file jobs: items done; -1 unknown
    qint64 filesTotal = -1;
    bool upload = false;
    bool paused = false;
    bool queued = false; ///< waits for another operation (queue mode)
    bool writes = false; ///< a tool's work that writes files: Panero asks before it quits
    std::function<void()> pauseResume; ///< empty: cannot pause
    std::function<void()> cancel;      ///< empty: cannot cancel
    std::function<void()> details;     ///< the progress window (file jobs)
};

/// A place with a status: Files, or one cloud drive (shape and colour, as OneDrive's).
struct PaneroActivitySource {
    enum State { UpToDate, Syncing, Paused, Offline, Error };
    QString id;      ///< "files", or the cloud drive's id
    QString label;   ///< "Files", "OneDrive"
    QIcon icon;
    State state = UpToDate;
    QString status;  ///< "Up to date", "Uploading 3 files"
    QString detail;  ///< "Last upload 14:02", "2 operations running"
    QString folder;  ///< the drive's folder (Open Folder); empty for Files
    QString actionText; ///< what the drive needs now ("Connect", "Solve…"): a button in place of Open
    std::function<void()> action;
};

/**
 * What the Activity shows (D-046 C1/D1, D-048 A1): the status of Files and of each
 * cloud drive, the operations running, and the history of finished ones.
 *
 * File jobs come from JobMan (trackJob()), renames from the file system, cloud
 * uploads, downloads and offline copies from the cloud module (setCloudSource(),
 * setCloudTransfers(), record()). The history is kept between sessions in
 * ~/.local/share/panero/activity.json (the last 30 days, at most 500 entries).
 * changed() is emitted at most a few times per second.
 */
class PaneroActivity : public QObject
{
    Q_OBJECT
public:
    static PaneroActivity *self();

    QList<PaneroActivitySource> sources() const; ///< Files first, then the cloud drives
    PaneroActivitySource source(const QString &id) const;
    /// The summary of everything (the window's "All activity").
    PaneroActivitySource overall() const;
    /// The summary of the cloud drives (the Cloud button, D-064): id "cloud"; with
    /// one drive that drive's state and icon.
    PaneroActivitySource cloudOverall() const;
    bool hasCloud() const { return !m_cloudOrder.isEmpty(); }
    /// Whether an item of @p source shows where @p selected is chosen: "" everything,
    /// "cloud" every cloud drive, else that source only.
    static bool inScope(const QString &source, const QString &selected);
    QList<PaneroActivityTransfer> transfers() const; ///< newest first
    QList<PaneroActivityTransfer> writing() const; ///< the tools' work that writes files (not the file jobs)
    const QList<PaneroActivityEntry> &history() const { return m_history; } ///< newest first
    int historyRevision() const { return m_revision; }

    // ---- what happens (producers)
    /// A file job (JobMan): shown while it runs, in the history when it ends.
    void trackJob(KrJob *job, const std::function<void(KrJob *)> &showDetails);
    /// Items about to be deleted that are folders (their icon in the history).
    void noteFolders(const QList<QUrl> &urls);
    /// A rename that succeeded (F2).
    void recordRename(const QUrl &from, const QUrl &to, bool folder);
    void record(const PaneroActivityEntry &entry);
    void setCloudSource(const PaneroActivitySource &source);
    void removeCloudSource(const QString &id);
    /// The running uploads and downloads of one cloud drive (replaces the earlier list).
    void setCloudTransfers(const QString &id, const QList<PaneroActivityTransfer> &transfers);
    /// An offline copy or another single transfer of the cloud module (empty name: ended).
    void setTransfer(const PaneroActivityTransfer &transfer);
    void removeTransfer(const QString &key);

    // ---- what the user does
    /// Clears the history of @p scope (inScope(); "" everything).
    void clearHistory(const QString &scope = QString());
    /// Show: the item in a panel (set by the main window).
    void setShowHandler(const std::function<void(const QUrl &)> &handler) { m_show = handler; }
    void show(const QUrl &url) const;
    /// The Activity is on screen: the cloud module asks its drives more often.
    void setWatched(bool watched);
    bool isWatched() const { return m_watchers > 0; }

    /// "Moved to Trash", "Copied" ...
    static QString actionText(PaneroActivityEntry::Action action);
    static QIcon actionIcon(PaneroActivityEntry::Action action);

Q_SIGNALS:
    void changed();
    void watchedChanged(bool watched);

private:
    explicit PaneroActivity(QObject *parent = nullptr);
    void scheduleChanged();
    void jobStarted(KrJob *job, KJob *kjob);
    void jobEnded(KrJob *job);
    void load();
    void scheduleSave();
    void save();
    QString historyFile() const;

    struct Job {
        QPointer<KrJob> job;
        PaneroActivityTransfer transfer;
        QSet<QString> folders; ///< top-level sources that are folders (KIO tells while copying)
        QUrl placed;           ///< where the (last) top-level item went (Show)
    };
    QHash<KrJob *, Job> m_jobs;
    QList<KrJob *> m_jobOrder; ///< newest first
    QHash<QString, PaneroActivitySource> m_cloud;
    QStringList m_cloudOrder;
    QHash<QString, QList<PaneroActivityTransfer>> m_cloudTransfers;
    QList<PaneroActivityTransfer> m_singles;
    QList<PaneroActivityEntry> m_history;
    QSet<QString> m_knownFolders; ///< noteFolders(), as URL strings
    int m_revision = 0;
    int m_watchers = 0;
    std::function<void(const QUrl &)> m_show;
    QTimer m_changed;
    QTimer m_save;
};

#endif // PANEROACTIVITY_H

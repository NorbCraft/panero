/*
    SPDX-FileCopyrightText: 2003 Csaba Karai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef SYNCHRONIZERUN_H
#define SYNCHRONIZERUN_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QUrl>

#include <KIO/AskUserActionInterface>
#include <KIO/Global>

class KJob;
class QWidget;
class SynchronizerFileItem;

/// Does what Synchronize Folders shows (review 1-23, 1-24): copies first, then the deletions.
///
/// - A file is looked at again before it is replaced or deleted. When it is no longer as it
///   was when the folders were compared, it stays as it is and is listed in notDone().
/// - Deletions on this computer go to the Trash in one step, which Ctrl+Z takes back.
/// - Retry tries again, Skip goes on without the file, Stop ends the whole run.
/// - Nothing that was left out counts as done.
///
/// The items belong to the Synchronizer and must live until finished().
class SynchronizeRun : public QObject
{
    Q_OBJECT
public:
    struct Options {
        QUrl leftBase, rightBase;
        bool toLeft = false;
        bool toRight = false;
        bool remove = false;
        bool askBeforeReplacing = false;
        bool trash = true; ///< deletions go to the Trash; else they are permanent
        int parallel = 1; ///< operations at the same time
        int timeOffset = 0; ///< seconds the clock of the right side is ahead
    };
    struct Count {
        int items = 0;
        KIO::filesize_t size = 0;
    };
    struct NotDone {
        QString name; ///< the path below the two folders
        QString reason;
        bool folder;
        bool changed; ///< it is no longer as it was when the folders were compared
    };

    SynchronizeRun(const QList<SynchronizerFileItem *> &items, const Options &options, QWidget *window, QObject *parent = nullptr);
    ~SynchronizeRun() override;

    void start();
    void pause(); ///< paused() comes when what runs now has ended
    void resume();
    void stop(); ///< ends at once; what was not begun is not done

    Count copiedToLeft() const { return m_done[ToLeft]; }
    Count copiedToRight() const { return m_done[ToRight]; }
    Count removed() const { return m_done[Remove]; }
    int total() const { return m_total; }
    bool wasStopped() const { return m_stopped; }
    const QList<NotDone> &notDone() const { return m_notDone; }

Q_SIGNALS:
    void progress();
    void paused();
    void finished();

private:
    enum Kind { ToLeft, ToRight, Remove };
    enum Step { Look, Work, Check };
    struct Task {
        SynchronizerFileItem *item = nullptr;
        Kind kind = ToLeft;
        Step step = Work;
        QUrl target;
        bool replace = false;
        KIO::filesize_t received = 0;
    };

    QUrl urlOf(SynchronizerFileItem *item, bool left) const;
    static QString nameOf(SynchronizerFileItem *item);
    static KIO::filesize_t sizeOf(const Task &task);
    bool isBelow(SynchronizerFileItem *item, const QSet<SynchronizerFileItem *> &folders) const;

    void next();
    void begin(Task task);
    void look(Task task);
    void work(Task task);
    void run(KJob *job, const Task &task);
    void jobFinished(KJob *job);
    void failed(KJob *job, const Task &task);
    void done(const Task &task);
    void leaveOut(const Task &task, const QString &reason, bool changed = false);
    void askNext();
    void renameAnswered(KIO::RenameDialog_Result result, const QUrl &newUrl, KJob *job);
    void skipAnswered(KIO::SkipDialog_Result result, KJob *job);

    void forgetKept(); ///< takes what is kept out of m_removals
    void beginRemoving();
    void moveToTrash();
    void check(Task task);
    void checked(const Task &task, bool gone);
    void end();

    const Options m_options;
    QPointer<QWidget> m_window;
    KIO::AskUserActionInterface *m_ask;

    QList<Task> m_copies; // in the order of the list: a folder before what is in it
    QList<Task> m_removals;
    QList<Task> m_toLookAt; // the files among m_removals
    QHash<KJob *, Task> m_running;
    QList<KJob *> m_questions; // failed jobs that wait for an answer; the first one is asked
    QHash<KJob *, Task> m_asked;
    QPointer<KJob> m_trashJob;
    QList<Task> m_toCheck; // what went to the Trash: is it gone?
    QHash<SynchronizerFileItem *, QList<Task>> m_goesWith; // what was in the folders of m_toCheck
    QList<QUrl> m_gone;
    QString m_trashReason;
    bool m_trashFailed = false;
    QSet<SynchronizerFileItem *> m_notMade; // folders that could not be made
    QSet<SynchronizerFileItem *> m_kept; // not to be deleted, with the folders they are in

    Count m_done[3];
    int m_total = 0;
    QList<NotDone> m_notDone;
    bool m_askReplace;
    bool m_skipExisting = false;
    bool m_renameExisting = false;
    bool m_replaceExisting = false;
    bool m_skipErrors = false;
    bool m_makingFolder = false; // nothing else is begun meanwhile
    int m_attributes = 0; // copies whose date and rights a worker is setting
    bool m_removing = false;
    bool m_looking = false; // a worker looks into the folders to be deleted
    bool m_paused = false;
    bool m_stopped = false;
    bool m_ended = false;
};

#endif

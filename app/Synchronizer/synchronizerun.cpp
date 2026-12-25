/*
    SPDX-FileCopyrightText: 2003 Csaba Karai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "synchronizerun.h"
#include "../JobMan/paneroaskuser.h"
#include "../JobMan/paneroundo.h"
#include "../ToolKit/panerowork.h"
#include "../panerowording.h"
#include "synchronizerfileitem.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QTimer>
#include <QWidget>

#include <KI18n/KLocalizedString>
#include <KIO/CopyJob>
#include <KIO/DeleteJob>
#include <KIO/FileCopyJob>
#include <KIO/FileUndoManager>
#include <KIO/MkdirJob>
#include <KIO/SimpleJob>
#include <KIO/StatJob>
#include <KJobWidgets/KJobWidgets>

#include <algorithm>
#include <cstdio>

#include <sys/stat.h>
#include <sys/types.h>
#include <utime.h>
#ifndef Q_OS_WIN
#include <grp.h>
#include <pwd.h>
#include <unistd.h>
#endif
#ifdef HAVE_POSIX_ACL
#include <sys/acl.h>
#ifdef HAVE_NON_POSIX_ACL_EXTENSIONS
#include <acl/libacl.h>
#endif
#endif

namespace
{
/// the copy gets the date, the owner, the rights and the ACL of its original, as far as allowed (on a worker)
void copyAttributes(const QString &path, time_t date, const QString &owner, const QString &group, mode_t mode, const QString &acl)
{
    const QByteArray file = QFile::encodeName(path);
    struct utimbuf times;
    times.actime = time(nullptr);
    times.modtime = date;
    utime(file.constData(), &times);

#ifndef Q_OS_WIN
    // -1 means no change; without the right to do so nothing happens
    QByteArray names(64 * 1024, Qt::Uninitialized);
    if (!owner.isEmpty()) {
        struct passwd entry, *found = nullptr;
        if (getpwnam_r(owner.toLocal8Bit().constData(), &entry, names.data(), size_t(names.size()), &found) == 0 && found)
            (void)!chown(file.constData(), found->pw_uid, gid_t(-1));
    }
    if (!group.isEmpty()) {
        struct group entry, *found = nullptr;
        if (getgrnam_r(group.toLocal8Bit().constData(), &entry, names.data(), size_t(names.size()), &found) == 0 && found)
            (void)!chown(file.constData(), uid_t(-1), found->gr_gid);
    }
#else
    Q_UNUSED(owner)
    Q_UNUSED(group)
#endif
    chmod(file.constData(), mode & 07777);

#ifdef HAVE_POSIX_ACL
    if (!acl.isNull()) {
        acl_t rights = acl_from_text(acl.toLatin1().constData());
        if (rights && !acl_valid(rights))
            acl_set_file(file.constData(), ACL_TYPE_ACCESS, rights);
        if (rights)
            acl_free(rights);
    }
#else
    Q_UNUSED(acl)
#endif
}

/// @p entry is the file that was there when the folders were compared
bool isAsCompared(const KIO::UDSEntry &entry, SynchronizerFileItem *item, bool left)
{
    const QString link = left ? item->leftLink() : item->rightLink();
    if (!link.isEmpty())
        return entry.stringValue(KIO::UDSEntry::UDS_LINK_DEST) == link;
    if (entry.isDir() || entry.isLink())
        return false;
    const long long date = entry.numberValue(KIO::UDSEntry::UDS_MODIFICATION_TIME, -1);
    return entry.numberValue(KIO::UDSEntry::UDS_SIZE, -1) == (long long)(left ? item->leftSize() : item->rightSize())
        && (date < 0 || qAbs(date - (long long)(left ? item->leftDate() : item->rightDate())) <= 1);
}
} // namespace

SynchronizeRun::SynchronizeRun(const QList<SynchronizerFileItem *> &items, const Options &options, QWidget *window, QObject *parent)
    : QObject(parent)
    , m_options(options)
    , m_window(window)
    , m_ask(new PaneroAskUser(this))
    , m_askReplace(options.askBeforeReplacing)
{
    connect(m_ask, &KIO::AskUserActionInterface::askUserRenameResult, this, &SynchronizeRun::renameAnswered);
    connect(m_ask, &KIO::AskUserActionInterface::askUserSkipResult, this, &SynchronizeRun::skipAnswered);

    for (SynchronizerFileItem *item : items) {
        if (!item->isMarked())
            continue;
        Task task;
        task.item = item;
        if (item->task() == TT_COPY_TO_LEFT && options.toLeft)
            task.kind = ToLeft;
        else if (item->task() == TT_COPY_TO_RIGHT && options.toRight)
            task.kind = ToRight;
        else if (item->task() == TT_DELETE && options.remove)
            task.kind = Remove;
        else
            continue;
        task.target = urlOf(item, task.kind != ToRight);
        (task.kind == Remove ? m_removals : m_copies) << task;
        if (task.kind == Remove && !item->isDir())
            m_toLookAt << task;
    }
    m_total = m_copies.size() + m_removals.size();
}

SynchronizeRun::~SynchronizeRun()
{
    if (!m_ended)
        stop();
}

QUrl SynchronizeRun::urlOf(SynchronizerFileItem *item, bool left) const
{
    // the name is set as it is: "notes.txt " (with a space at the end) is another file
    // than "notes.txt", and "#", "?" and "%" are part of a name
    const QString folder = left ? item->leftDirectory() : item->rightDirectory();
    const QString name = left ? item->leftName() : item->rightName();
    QUrl url = left ? m_options.leftBase : m_options.rightBase;
    QString path = url.path();
    if (!path.endsWith(QLatin1Char('/')))
        path += QLatin1Char('/');
    url.setPath(path + (folder.isEmpty() ? QString() : folder + QLatin1Char('/')) + name, QUrl::DecodedMode);
    return url;
}

QString SynchronizeRun::nameOf(SynchronizerFileItem *item)
{
    const bool left = item->existsInLeft();
    const QString folder = left ? item->leftDirectory() : item->rightDirectory();
    const QString name = left ? item->leftName() : item->rightName();
    return folder.isEmpty() ? name : folder + QLatin1Char('/') + name;
}

KIO::filesize_t SynchronizeRun::sizeOf(const Task &task)
{
    return task.kind == ToLeft ? task.item->rightSize() : task.item->leftSize();
}

bool SynchronizeRun::isBelow(SynchronizerFileItem *item, const QSet<SynchronizerFileItem *> &folders) const
{
    for (SynchronizerFileItem *p = item->parent(); p; p = p->parent()) {
        if (folders.contains(p))
            return true;
    }
    return false;
}

void SynchronizeRun::start()
{
    next();
}

void SynchronizeRun::pause()
{
    m_paused = true;
    next();
}

void SynchronizeRun::resume()
{
    m_paused = false;
    next();
}

void SynchronizeRun::stop()
{
    if (m_ended)
        return;
    m_stopped = true;
    const QList<KJob *> jobs = m_running.keys() + m_asked.keys();
    m_running.clear();
    m_asked.clear();
    m_questions.clear();
    if (m_trashJob)
        m_trashJob->kill(KJob::Quietly);
    for (KJob *job : jobs) {
        disconnect(job, nullptr, this, nullptr);
        job->kill(KJob::Quietly); // KIO writes beside a file that is there: it stays whole
        job->deleteLater();
    }
    end();
}

void SynchronizeRun::end()
{
    if (m_ended)
        return;
    m_ended = true;
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: synchronize finished left=%d right=%d removed=%d of=%d notdone=%d stopped=%d\n", m_done[ToLeft].items,
                m_done[ToRight].items, m_done[Remove].items, m_total, int(m_notDone.size()), int(m_stopped));
    QTimer::singleShot(0, this, &SynchronizeRun::finished);
}

void SynchronizeRun::next()
{
    if (m_ended)
        return;
    const bool idle = m_running.isEmpty() && m_asked.isEmpty() && !m_trashJob && !m_looking && !m_attributes;
    if (m_paused) {
        if (idle)
            emit paused();
        return;
    }
    while (!m_makingFolder && !m_paused && !m_ended && m_running.size() < qMax(1, m_options.parallel)) {
        if (!m_copies.isEmpty()) {
            begin(m_copies.takeFirst());
        } else if (!m_running.isEmpty() || !m_asked.isEmpty() || m_trashJob || m_looking || m_attributes) {
            return; // deletions wait until everything is copied, the end until everything has ended
        } else if (!m_toLookAt.isEmpty()) {
            // every file is looked at before the first one is deleted
            while (!m_toLookAt.isEmpty() && m_running.size() < qMax(1, m_options.parallel))
                look(m_toLookAt.takeFirst());
        } else if (!m_removals.isEmpty() && !m_removing) {
            beginRemoving();
        } else if (!m_removals.isEmpty() && m_options.trash) {
            moveToTrash();
        } else if (!m_removals.isEmpty()) {
            begin(m_removals.takeFirst());
        } else if (!m_toCheck.isEmpty()) {
            // KIO does not say what the Trash left out
            while (!m_toCheck.isEmpty() && m_running.size() < qMax(1, m_options.parallel))
                check(m_toCheck.takeFirst());
        } else {
            end();
            return;
        }
    }
}

void SynchronizeRun::begin(Task task)
{
    SynchronizerFileItem *item = task.item;
    if (task.kind != Remove && isBelow(item, m_notMade)) {
        // its folder is in the list
        if (item->isDir())
            m_notMade << item;
        return;
    }
    if (task.kind != Remove && !item->isDir() && (task.kind == ToLeft ? item->existsInLeft() : item->existsInRight()))
        look(task);
    else
        work(task);
}

void SynchronizeRun::look(Task task)
{
    task.step = Look;
    run(KIO::statDetails(task.target, KIO::StatJob::DestinationSide, KIO::StatBasic | KIO::StatTime, KIO::HideProgressInfo), task);
}

void SynchronizeRun::work(Task task)
{
    task.step = Work;
    task.received = 0;
    SynchronizerFileItem *item = task.item;
    if (task.kind == Remove) {
        // folder by folder from the inside: a folder that has something else in it stays
        run(item->isDir() ? static_cast<KJob *>(KIO::rmdir(task.target)) : KIO::del(task.target, KIO::HideProgressInfo), task);
        return;
    }
    if (item->isDir()) {
        m_makingFolder = true;
        run(KIO::mkdir(task.target), task);
        return;
    }
    const KIO::JobFlags flags = (task.replace ? KIO::Overwrite : KIO::DefaultFlags) | KIO::HideProgressInfo;
    const QString link = task.kind == ToLeft ? item->rightLink() : item->leftLink();
    if (link.isNull())
        run(KIO::file_copy(urlOf(item, task.kind != ToLeft), task.target, -1, flags), task);
    else
        run(KIO::symlink(link, task.target, flags), task);
}

void SynchronizeRun::run(KJob *job, const Task &task)
{
    job->setAutoDelete(false); // a question about it may follow
    KJobWidgets::setWindow(job, m_window);
    m_running.insert(job, task);
    connect(job, &KJob::result, this, &SynchronizeRun::jobFinished);
    if (task.step == Work && task.kind != Remove) {
        connect(job, &KJob::processedSize, this, [this](KJob *copy, qulonglong size) {
            auto it = m_running.find(copy);
            if (it == m_running.end())
                return;
            m_done[it->kind].size += size - it->received;
            it->received = size;
            emit progress();
        });
    }
}

void SynchronizeRun::jobFinished(KJob *job)
{
    if (!m_running.contains(job))
        return;
    Task task = m_running.take(job);
    SynchronizerFileItem *item = task.item;
    const int error = job->error();
    const bool gone = error == KIO::ERR_DOES_NOT_EXIST;

    if (task.step == Check) {
        job->deleteLater();
        checked(task, gone);
        next();
        return;
    }
    if (task.step == Look) {
        job->deleteLater();
        const bool left = task.kind != ToRight;
        if (!error && !isAsCompared(static_cast<KIO::StatJob *>(job)->statResult(), item, left)) {
            leaveOut(task, i18n("changed since the comparison"), true);
        } else if (task.kind != Remove) {
            // gone: copied without replacing; a place that cannot be looked at says why itself
            task.replace = !gone && !m_askReplace;
            work(task);
        }
        next();
        return;
    }

    if (item->isDir() && task.kind != Remove)
        m_makingFolder = false;
    if (!error || (task.kind == Remove && gone) || (item->isDir() && task.kind != Remove && error == KIO::ERR_DIR_ALREADY_EXIST)) {
        job->deleteLater();
        done(task);
        next();
        return;
    }
    m_done[task.kind].size -= task.received;
    task.received = 0;
    failed(job, task);
    next();
}

void SynchronizeRun::failed(KJob *job, const Task &task)
{
    if (task.kind == Remove && task.item->isDir()) {
        job->deleteLater();
        leaveOut(task, i18n("the folder is not empty"));
        return;
    }
    if (job->error() == KIO::ERR_FILE_ALREADY_EXIST && task.kind != Remove
        && !(task.kind == ToLeft ? task.item->existsInLeft() : task.item->existsInRight())) {
        job->deleteLater();
        leaveOut(task, i18n("a file with this name was made since the comparison"), true);
        return;
    }
    m_asked.insert(job, task);
    m_questions << job;
    if (m_questions.size() == 1)
        askNext();
}

void SynchronizeRun::askNext()
{
    while (!m_questions.isEmpty() && !m_ended) {
        KJob *job = m_questions.first();
        Task task = m_asked.value(job);
        SynchronizerFileItem *item = task.item;
        const bool exists = job->error() == KIO::ERR_FILE_ALREADY_EXIST && task.kind != Remove;
        if (exists && (m_replaceExisting || m_renameExisting)) {
            // answered for all: begun again like the other copies, so many at a time as they are
            if (m_renameExisting)
                task.target = PaneroAskUser::keepBothUrl(task.target);
            m_questions.removeFirst();
            m_asked.remove(job);
            job->deleteLater();
            m_copies.prepend(task);
            continue;
        }
        if (exists && !m_skipExisting) {
            const bool toLeft = task.kind == ToLeft;
            auto date = [](time_t time) { return QDateTime::fromSecsSinceEpoch(time); };
            m_ask->askUserRename(job, QString(), urlOf(item, !toLeft), task.target,
                                 KIO::RenameDialog_Overwrite | KIO::RenameDialog_Skip | KIO::RenameDialog_MultipleItems,
                                 toLeft ? item->rightSize() : item->leftSize(), toLeft ? item->leftSize() : item->rightSize(), QDateTime(),
                                 QDateTime(), date(toLeft ? item->rightDate() : item->leftDate()), date(toLeft ? item->leftDate() : item->rightDate()));
            return;
        }
        if (!exists && !m_skipErrors) {
            m_ask->askUserSkip(job, KIO::SkipDialog_MultipleItems, job->errorString());
            return;
        }
        m_questions.removeFirst();
        m_asked.remove(job);
        leaveOut(task, exists ? i18n("already there, skipped") : job->errorString());
        job->deleteLater();
    }
}

void SynchronizeRun::renameAnswered(KIO::RenameDialog_Result result, const QUrl &newUrl, KJob *job)
{
    if (m_ended || !m_asked.contains(job))
        return;
    Task task = m_asked.take(job);
    m_questions.removeAll(job);
    job->deleteLater();
    switch (result) {
    case KIO::Result_OverwriteAll:
        m_askReplace = false;
        m_replaceExisting = true;
        Q_FALLTHROUGH();
    case KIO::Result_Overwrite:
        task.replace = true;
        work(task);
        break;
    case KIO::Result_AutoRename:
        m_renameExisting = true;
        task.target = PaneroAskUser::keepBothUrl(task.target);
        work(task);
        break;
    case KIO::Result_Rename:
        task.target = newUrl;
        work(task);
        break;
    case KIO::Result_AutoSkip:
        m_skipExisting = true;
        Q_FALLTHROUGH();
    default:
        leaveOut(task, i18n("already there, skipped"));
        break;
    }
    askNext();
    next();
}

void SynchronizeRun::skipAnswered(KIO::SkipDialog_Result result, KJob *job)
{
    if (m_ended || !m_asked.contains(job))
        return;
    if (result == KIO::Result_Cancel) {
        stop();
        return;
    }
    const Task task = m_asked.take(job);
    m_questions.removeAll(job);
    job->deleteLater();
    if (result == KIO::Result_Retry) {
        begin(task); // looks again too: the file may be another one now
    } else {
        m_skipErrors = m_skipErrors || result == KIO::Result_AutoSkip;
        leaveOut(task, job->errorString());
    }
    askNext();
    next();
}

void SynchronizeRun::done(const Task &task)
{
    SynchronizerFileItem *item = task.item;
    m_done[task.kind].items++;
    m_done[task.kind].size += sizeOf(task) - task.received;
    if (task.kind != Remove && task.target.isLocalFile()) {
        const QString path = task.target.toLocalFile();
        const bool link = !(task.kind == ToLeft ? item->rightLink() : item->leftLink()).isEmpty();
        if (!link) { // (the date and the rights would be those of the file it leads to)
            const bool left = task.kind == ToLeft;
            const time_t date = left ? item->rightDate() - m_options.timeOffset : item->leftDate() + m_options.timeOffset;
            const QString owner = left ? item->rightOwner() : item->leftOwner(), group = left ? item->rightGroup() : item->leftGroup();
            const mode_t mode = left ? item->rightMode() : item->leftMode();
            const QString acl = left ? item->rightACL() : item->leftACL();
            const bool folder = item->isDir();
            m_attributes++;
            m_makingFolder = m_makingFolder || folder; // what is in it comes after its rights, as ever
            PaneroWork::run(this, [path, date, owner, group, mode, acl]() {
                copyAttributes(path, date, owner, group, mode, acl);
                return true;
            }, [this, folder](bool) {
                m_attributes--;
                if (folder)
                    m_makingFolder = false;
                next();
            });
        }
    }
    emit progress();
}

void SynchronizeRun::leaveOut(const Task &task, const QString &reason, bool changed)
{
    SynchronizerFileItem *item = task.item;
    m_notDone << NotDone{nameOf(item), reason, item->isDir(), changed};
    if (task.kind != Remove) {
        if (item->isDir())
            m_notMade << item;
        return;
    }
    for (SynchronizerFileItem *p = item; p; p = p->parent())
        m_kept << p;
}

void SynchronizeRun::forgetKept()
{
    QList<Task> rest;
    for (const Task &task : qAsConst(m_removals)) {
        if (!m_kept.contains(task.item))
            rest << task;
    }
    m_removals = rest;
}

void SynchronizeRun::beginRemoving()
{
    m_removing = true;
    forgetKept();
    if (!m_options.trash) {
        std::reverse(m_removals.begin(), m_removals.end()); // what is in a folder before the folder
        return;
    }
    // A folder goes to the Trash whole, with what is in it: only when all of that is in the list.
    // (The comparison leaves out what its filter leaves out; and something may have come since.)
    QStringList folders;
    QSet<QString> listed;
    for (const Task &task : qAsConst(m_removals)) {
        const QString path = task.target.toLocalFile();
        listed << path;
        if (task.item->isDir())
            folders << path;
    }
    m_looking = true;
    PaneroWork::run(this, [folders, listed]() {
        QSet<QString> others;
        for (const QString &folder : folders) {
            if (QFileInfo(folder).isSymLink())
                continue; // only the link goes
            QDirIterator entries(folder, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
            while (entries.hasNext()) {
                if (!listed.contains(entries.next())) {
                    others << folder;
                    break;
                }
            }
        }
        return others;
    }, [this](const QSet<QString> &others) {
        m_looking = false;
        if (m_ended)
            return;
        const QList<Task> removals = m_removals;
        for (const Task &task : removals) {
            if (others.contains(task.target.toLocalFile()))
                leaveOut(task, i18n("the folder is not empty"));
        }
        forgetKept();
        next();
    });
}

void SynchronizeRun::moveToTrash()
{
    QSet<SynchronizerFileItem *> all;
    for (const Task &task : qAsConst(m_removals))
        all << task.item;
    QList<QUrl> urls;
    for (const Task &task : qAsConst(m_removals)) {
        // a folder goes with everything in it
        SynchronizerFileItem *top = task.item;
        for (SynchronizerFileItem *p = top->parent(); p; p = p->parent()) {
            if (all.contains(p))
                top = p;
        }
        if (top == task.item) {
            urls << task.target;
            m_toCheck << task;
        } else {
            m_goesWith[top] << task;
        }
    }
    m_removals.clear();
    if (urls.isEmpty())
        return;
    KIO::CopyJob *job = KIO::trash(urls, KIO::HideProgressInfo); // asks by itself when one fails
    KJobWidgets::setWindow(job, m_window);
    KIO::FileUndoManager::self()->recordJob(KIO::FileUndoManager::Trash, urls, QUrl(QStringLiteral("trash:/")), job);
    m_trashJob = job;
    connect(job, &KJob::result, this, [this](KJob *trash) {
        m_trashJob = nullptr;
        m_trashFailed = trash->error();
        m_trashReason = trash->error() ? trash->errorString() : i18n("skipped");
        next();
    });
}

void SynchronizeRun::check(Task task)
{
    task.step = Check;
    run(KIO::statDetails(task.target, KIO::StatJob::DestinationSide, KIO::StatNoDetails, KIO::HideProgressInfo), task);
}

void SynchronizeRun::checked(const Task &task, bool gone)
{
    if (!gone) {
        leaveOut(task, m_trashReason);
        return;
    }
    done(task);
    for (const Task &below : m_goesWith.value(task.item))
        done(below);
    m_gone << task.target;
    if (m_toCheck.isEmpty() && m_running.isEmpty() && !m_trashFailed) // else it is no step of Undo
        PaneroUndo::self()->noteTrashed(m_gone);
}

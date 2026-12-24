/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneronewfiles.h"

#include "panerotrashcopy.h"

#include <KIO/CopyJob>
#include <KIO/FileCopyJob>
#include <KLocalizedString>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QRandomGenerator>
#include <QThread>

#include <memory>

using PaneroSafeWriter::Outcome;

bool PaneroNewFiles::taken(const QString &path)
{
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}

namespace
{
QString nameOf(const QString &path)
{
    return QFileInfo(path).fileName();
}

/// "name.jpg", then "name (2).jpg", "name (3).jpg" …
QString numbered(const QString &path, int n)
{
    if (n < 2)
        return path;
    const QFileInfo info(path);
    const QString suffix = info.suffix().isEmpty() ? QString() : QLatin1Char('.') + info.suffix();
    return info.dir().filePath(QStringLiteral("%1 (%2)%3").arg(info.completeBaseName()).arg(n).arg(suffix));
}

/// @p work on a thread of its own (a disk can take its time), @p then in the program's.
/// (No QtConcurrent: a tool's plugin has its own copy of this code, and the pool may be busy.)
void onWorker(const std::function<void()> &work, const std::function<void()> &then)
{
    QThread *thread = QThread::create(work);
    QObject::connect(thread, &QThread::finished, qApp, [thread, then]() {
        thread->deleteLater();
        then();
    });
    thread->start();
}

/// The items of the Trash that @p job (a KIO::trash) made, by the path each had.
QHash<QString, QUrl> itemsOf(KJob *job, const QStringList &paths)
{
    QHash<QString, QUrl> items;
    auto *copy = qobject_cast<KIO::Job *>(job);
    if (!copy)
        return items;
    const KIO::MetaData data = copy->metaData();
    for (const QString &path : paths) {
        const QString url = data.value(QStringLiteral("trashURL-") + path);
        if (!url.isEmpty())
            items.insert(path, QUrl(url));
    }
    return items;
}

struct Return {
    QHash<QString, QUrl> items;
    QStringList failed;
    std::function<void(const QStringList &)> done;
};

void bringNextBack(const std::shared_ptr<Return> &state)
{
    if (state->items.isEmpty()) {
        state->done(state->failed);
        return;
    }
    const QString path = state->items.begin().key();
    const QUrl item = state->items.begin().value();
    state->items.erase(state->items.begin());
    KIO::FileCopyJob *job = KIO::file_move(item, QUrl::fromLocalFile(path), -1, KIO::HideProgressInfo);
    QObject::connect(job, &KJob::result, qApp, [state, path](KJob *job) {
        if (job->error())
            state->failed.append(nameOf(path));
        bringNextBack(state);
    });
}

/// Brings @p items back to their places, one after the other; @p done gets the names that failed.
void bringBack(const QHash<QString, QUrl> &items, const std::function<void(const QStringList &failed)> &done)
{
    auto state = std::make_shared<Return>();
    state->items = items;
    state->done = done;
    bringNextBack(state);
}

struct Work {
    QVector<PaneroNewFiles::File> files;
    bool keepExisting = false;
    QStringList replace;
    PaneroNewFiles::Placed placed;
};

/// Every staged file is complete on the disk and readable like any new file.
void flushAll(Work &work)
{
    for (const PaneroNewFiles::File &file : qAsConst(work.files)) {
        PaneroSafeWriter::giveNewFileMode(file.staged);
        if (!PaneroSafeWriter::syncFile(file.staged)) {
            work.placed.error = i18n("“%1” could not be written to the disk.", nameOf(file.target));
            return;
        }
    }
}

void nameAll(Work &work)
{
    for (const PaneroNewFiles::File &file : qAsConst(work.files)) {
        QString path = file.target;
        PaneroSafeWriter::Commit done;
        for (int n = 1; n < 10000; ++n) {
            path = work.keepExisting ? numbered(file.target, n) : file.target;
            done = PaneroSafeWriter::giveName(file.staged, path);
            if (done.outcome != Outcome::Exists || !work.keepExisting)
                break;
        }
        if (done.outcome != Outcome::Done) {
            work.placed.error = i18n("“%1” could not be put in place.", nameOf(file.target)) + QLatin1Char('\n')
                + (done.outcome == Outcome::Exists ? i18n("A file of that name is there now.") : done.detail);
            break;
        }
        PaneroSafeWriter::Original made = PaneroSafeWriter::snapshot(path);
        made.path = path;
        work.placed.files.append(made);
    }
    if (work.placed.error.isEmpty())
        return;
    for (const PaneroSafeWriter::Original &made : qAsConst(work.placed.files))
        QFile::remove(made.path);
    work.placed.files.clear();
}
}

QStringList PaneroNewFiles::Placed::paths() const
{
    QStringList list;
    for (const PaneroSafeWriter::Original &file : files)
        list << file.path;
    return list;
}

QString PaneroNewFiles::stagedName(const QString &folder, const QString &word, const QString &suffix)
{
    const QDir dir(folder);
    QString name;
    do {
        name = dir.filePath(QStringLiteral(".panero-%1-%2.%3").arg(word).arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0')).arg(suffix));
    } while (PaneroNewFiles::taken(name));
    return name;
}

void PaneroNewFiles::place(const QVector<File> &files, bool keepExisting, const QStringList &replace, QObject *context, const std::function<void(const Placed &)> &done)
{
    auto work = std::make_shared<Work>();
    work->files = files;
    work->keepExisting = keepExisting;
    work->replace = keepExisting ? QStringList() : replace;
    const QPointer<QObject> guard(context);
    const auto end = [work, guard, done]() {
        if (guard)
            done(work->placed);
    };
    // nothing new stays, and what was replaced comes back
    const auto giveUp = [work, end]() {
        for (const File &file : qAsConst(work->files))
            QFile::remove(file.staged);
        const QHash<QString, QUrl> items = work->placed.replaced;
        work->placed.replaced.clear();
        bringBack(items, [work, end](const QStringList &failed) {
            if (!failed.isEmpty())
                work->placed.error += QLatin1Char('\n') + i18n("Still in the Trash: %1", failed.join(QStringLiteral(", ")));
            end();
        });
    };
    const auto name = [work, end, giveUp]() {
        onWorker([work]() { nameAll(*work); }, [work, end, giveUp]() { work->placed.error.isEmpty() ? end() : giveUp(); });
    };
    onWorker([work]() { flushAll(*work); }, [work, name, giveUp]() {
        if (!work->placed.error.isEmpty()) {
            giveUp();
            return;
        }
        QStringList old;
        QList<QUrl> urls;
        for (const QString &path : qAsConst(work->replace)) {
            if (PaneroNewFiles::taken(path)) {
                old << path;
                urls << QUrl::fromLocalFile(path);
            }
        }
        if (old.isEmpty()) {
            name();
            return;
        }
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: new files replacing %s", qPrintable(old.join(QLatin1Char('|'))));
        KIO::CopyJob *job = KIO::trash(urls, KIO::HideProgressInfo);
        QObject::connect(job, &KJob::result, qApp, [work, old, name, giveUp](KJob *job) {
            work->placed.replaced = itemsOf(job, old);
            const QString error = job->error() ? job->errorString() : QString();
            const auto go = [work, error, name, giveUp]() {
                if (error.isEmpty()) {
                    name();
                    return;
                }
                work->placed.error = i18n("The file of the same name could not be moved to the Trash, so it was not replaced.") + QLatin1Char('\n') + error;
                giveUp();
            };
            // the job did not say where they are: look for them
            QStringList unknown;
            for (const QString &path : old) {
                if (!PaneroNewFiles::taken(path) && !work->placed.replaced.contains(path))
                    unknown << path;
            }
            if (unknown.isEmpty()) {
                go();
                return;
            }
            PaneroTrashCopy::find(unknown, [work, go](const QHash<QString, QUrl> &items) {
                for (auto it = items.cbegin(); it != items.cend(); ++it)
                    work->placed.replaced.insert(it.key(), it.value());
                go();
            });
        });
    });
}

void PaneroNewFiles::takeBack(const Placed &placed, const std::function<void(const QString &)> &done)
{
    auto errors = std::make_shared<QStringList>();
    QList<QUrl> urls;
    QHash<QString, QUrl> back = placed.replaced;
    for (const PaneroSafeWriter::Original &file : placed.files) {
        if (!PaneroNewFiles::taken(file.path)) {
            errors->append(i18n("“%1” is no longer there.", nameOf(file.path)));
        } else if (PaneroSafeWriter::changed(file)) {
            errors->append(i18n("“%1” was changed since, so it stays.", nameOf(file.path)));
            back.remove(file.path);
        } else {
            urls << QUrl::fromLocalFile(file.path);
        }
    }
    const auto restore = [errors, done](const QHash<QString, QUrl> &items) {
        bringBack(items, [errors, done](const QStringList &failed) {
            if (!failed.isEmpty())
                errors->append(i18n("Still in the Trash: %1", failed.join(QStringLiteral(", "))));
            done(errors->join(QLatin1Char('\n')));
        });
    };
    if (urls.isEmpty()) {
        restore(back);
        return;
    }
    KIO::CopyJob *job = KIO::trash(urls, KIO::HideProgressInfo);
    QObject::connect(job, &KJob::result, qApp, [errors, back, restore](KJob *job) {
        QHash<QString, QUrl> items = back;
        if (job->error()) {
            errors->append(job->errorString());
            for (const QString &path : back.keys()) {
                if (PaneroNewFiles::taken(path))
                    items.remove(path); // the new one is still in its place
            }
        }
        restore(items);
    });
}

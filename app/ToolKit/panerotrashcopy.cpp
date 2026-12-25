/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotrashcopy.h"

#include "../panerowording.h"
#include "panerorecyclebin.h"
#include "panerosafewriter.h"

#include <KIO/CopyJob>
#include <KIO/FileCopyJob>
#include <KIO/ListJob>
#include <KIO/UDSEntry>
#include <KLocalizedString>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPair>
#include <QSet>
#include <QTemporaryFile>
#include <QThread>

#include <memory>

namespace
{
#ifdef Q_OS_WIN
/// @p work on a thread of its own (Windows moves files there one after the other), @p then in
/// the program's.
void onWorker(const std::function<void()> &work, const std::function<void()> &then)
{
    QThread *thread = QThread::create(work);
    QObject::connect(thread, &QThread::finished, qApp, [thread, then]() {
        thread->deleteLater();
        then();
    });
    thread->start();
}

PaneroRecycleBin::Item itemAt(const QUrl &trashed, const QString &path)
{
    PaneroRecycleBin::Item item;
    item.originalPath = QDir::toNativeSeparators(path);
    item.recycledPath = QDir::toNativeSeparators(trashed.toLocalFile());
    return item;
}
#else
const QUrl trashRoot()
{
    return QUrl(QStringLiteral("trash:/"));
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
#endif
}

#ifdef Q_OS_WIN
// Windows' Recycle Bin: KDE's trash:/ can neither take a copy there nor say where an item is

void PaneroTrashCopy::keep(const QStringList &paths, const std::function<void(const QString &)> &done)
{
    auto problem = std::make_shared<QString>();
    onWorker([paths, problem]() {
        for (const QString &path : paths) {
            *problem = PaneroRecycleBin::keepCopy(path);
            if (!problem->isEmpty())
                return;
        }
    }, [problem, done]() { done(*problem); });
}

void PaneroTrashCopy::move(const QStringList &paths, const std::function<void(const QString &, const QHash<QString, QUrl> &)> &done)
{
    auto problem = std::make_shared<QString>();
    auto items = std::make_shared<QHash<QString, QUrl>>();
    onWorker([paths, problem, items]() {
        for (const QString &path : paths) {
            PaneroRecycleBin::Item item;
            if (!PaneroRecycleBin::moveThere(path, &item)) {
                *problem = i18n("“%1” could not be moved to the Recycle Bin. A program may have it open, or its drive has no Recycle Bin.", QFileInfo(path).fileName());
                return;
            }
            if (item.recycledPath.isEmpty())
                item.recycledPath = PaneroRecycleBin::findRecycled(item);
            if (!item.recycledPath.isEmpty())
                items->insert(path, QUrl::fromLocalFile(QDir::fromNativeSeparators(item.recycledPath)));
        }
    }, [problem, items, done]() { done(*problem, *items); });
}

void PaneroTrashCopy::find(const QStringList &paths, const std::function<void(const QHash<QString, QUrl> &)> &done)
{
    auto items = std::make_shared<QHash<QString, QUrl>>();
    onWorker([paths, items]() {
        for (const QString &path : paths) {
            const QString recycled = PaneroRecycleBin::findRecycled(PaneroRecycleBin::Item{QDir::toNativeSeparators(path), QString(), QDateTime()});
            if (!recycled.isEmpty())
                items->insert(path, QUrl::fromLocalFile(QDir::fromNativeSeparators(recycled)));
        }
    }, [items, done]() { done(*items); });
}

void PaneroTrashCopy::bringBack(const QUrl &trashed, const QString &path, const std::function<void(const QString &)> &done)
{
    auto problem = std::make_shared<QString>();
    onWorker([trashed, path, problem]() { *problem = PaneroRecycleBin::restore(itemAt(trashed, path)); }, [problem, done]() { done(*problem); });
}
#else

void PaneroTrashCopy::keep(const QStringList &paths, const std::function<void(const QString &)> &done)
{
    QList<QUrl> urls;
    for (const QString &path : paths)
        urls.append(QUrl::fromLocalFile(path));
    auto *job = KIO::copy(urls, trashRoot(), KIO::HideProgressInfo);
    QObject::connect(job, &KJob::result, qApp, [done](KJob *job) {
        done(job->error() ? job->errorString() : QString());
    });
}

void PaneroTrashCopy::move(const QStringList &paths, const std::function<void(const QString &, const QHash<QString, QUrl> &)> &done)
{
    QList<QUrl> urls;
    for (const QString &path : paths)
        urls << QUrl::fromLocalFile(path);
    KIO::CopyJob *job = KIO::trash(urls, KIO::HideProgressInfo);
    QObject::connect(job, &KJob::result, qApp, [paths, done](KJob *job) {
        const QHash<QString, QUrl> items = itemsOf(job, paths);
        const QString problem = job->error() ? job->errorString() : QString();
        // the job did not say where they are: look for them
        QStringList unknown;
        for (const QString &path : paths) {
            const QFileInfo there(path);
            if (!there.exists() && !there.isSymLink() && !items.contains(path))
                unknown << path;
        }
        if (unknown.isEmpty()) {
            done(problem, items);
            return;
        }
        find(unknown, [problem, items, done](const QHash<QString, QUrl> &found) {
            QHash<QString, QUrl> all = items;
            for (auto it = found.cbegin(); it != found.cend(); ++it)
                all.insert(it.key(), it.value());
            done(problem, all);
        });
    });
}

void PaneroTrashCopy::bringBack(const QUrl &trashed, const QString &path, const std::function<void(const QString &)> &done)
{
    KIO::FileCopyJob *job = KIO::file_move(trashed, QUrl::fromLocalFile(path), -1, KIO::HideProgressInfo);
    QObject::connect(job, &KJob::result, qApp, [done](KJob *job) { done(job->error() ? job->errorString() : QString()); });
}

void PaneroTrashCopy::find(const QStringList &paths, const std::function<void(const QHash<QString, QUrl> &)> &done)
{
    auto *list = KIO::listDir(trashRoot(), KIO::HideProgressInfo, false);
    const QSet<QString> wanted(paths.cbegin(), paths.cend());
    // per original path: the deletion time and the item
    auto best = std::make_shared<QHash<QString, QPair<QString, QUrl>>>();
    QObject::connect(list, &KIO::ListJob::entries, list, [wanted, best](KIO::Job *, const KIO::UDSEntryList &entries) {
        for (const KIO::UDSEntry &entry : entries) {
            const QString original = entry.stringValue(KIO::UDSEntry::UDS_EXTRA);
            if (!wanted.contains(original))
                continue;
            const QString deleted = entry.stringValue(KIO::UDSEntry::UDS_EXTRA + 1);
            auto found = best->find(original);
            if (found == best->end() || deleted >= found->first) {
                QUrl url = trashRoot();
                url.setPath(QLatin1Char('/') + entry.stringValue(KIO::UDSEntry::UDS_NAME));
                best->insert(original, qMakePair(deleted, url));
            }
        }
    });
    QObject::connect(list, &KJob::result, qApp, [best, done](KJob *) {
        QHash<QString, QUrl> items;
        for (auto it = best->cbegin(); it != best->cend(); ++it)
            items.insert(it.key(), it.value().second);
        done(items);
    });
}

#endif

void PaneroTrashCopy::restore(const QUrl &trashed, const QString &path, const std::function<void(const QString &)> &done)
{
    keep({path}, [trashed, path, done](const QString &error) {
        if (!error.isEmpty()) {
            done(PANERO_TEXT(i18n("The present file could not be copied to the Trash first."), i18n("The present file could not be copied to the Recycle Bin first.")) + QLatin1Char('\n') + error);
            return;
        }
        const QString folder = QFileInfo(path).absolutePath();
        QSharedPointer<QTemporaryFile> staged = PaneroSafeWriter::stage(folder);
        if (!staged->open()) {
            done(i18n("Panero cannot write in %1.", folder));
            return;
        }
        auto *get = KIO::file_copy(trashed, QUrl::fromLocalFile(PaneroSafeWriter::release(*staged)), -1, KIO::Overwrite | KIO::HideProgressInfo);
        QObject::connect(get, &KJob::result, qApp, [staged, path, done](KJob *job) {
            if (job->error()) {
                done(job->errorString());
                return;
            }
            const PaneroSafeWriter::Commit result = PaneroSafeWriter::commit(*staged, PaneroSafeWriter::snapshot(path));
            if (result.outcome != PaneroSafeWriter::Outcome::Done) {
                done(result.outcome == PaneroSafeWriter::Outcome::ReadOnly ? i18n("The file is read-only.")
                         : result.detail.isEmpty()                         ? i18n("The file could not be replaced.")
                                                                           : result.detail);
                return;
            }
            done(QString());
        });
    });
}

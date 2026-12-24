/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotrashcopy.h"
#include "panerosafewriter.h"

#include <KIO/CopyJob>
#include <KIO/FileCopyJob>
#include <KIO/ListJob>
#include <KIO/UDSEntry>
#include <KLocalizedString>

#include <QCoreApplication>
#include <QFileInfo>
#include <QPair>
#include <QSet>
#include <QTemporaryFile>

#include <memory>

namespace
{
const QUrl trashRoot()
{
    return QUrl(QStringLiteral("trash:/"));
}
}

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

void PaneroTrashCopy::restore(const QUrl &trashed, const QString &path, const std::function<void(const QString &)> &done)
{
    keep({path}, [trashed, path, done](const QString &error) {
        if (!error.isEmpty()) {
            done(i18n("The present file could not be copied to the Trash first.") + QLatin1Char('\n') + error);
            return;
        }
        const QString folder = QFileInfo(path).absolutePath();
        QSharedPointer<QTemporaryFile> staged = PaneroSafeWriter::stage(folder);
        if (!staged->open()) {
            done(i18n("Panero cannot write in %1.", folder));
            return;
        }
        staged->close();
        auto *get = KIO::file_copy(trashed, QUrl::fromLocalFile(staged->fileName()), -1, KIO::Overwrite | KIO::HideProgressInfo);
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

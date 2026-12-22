/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotextremote.h"

#include "../ToolKit/panerotrashcopy.h"

#include <KIO/FileCopyJob>
#include <KIO/StatJob>
#include <KIO/UDSEntry>
#include <KLocalizedString>

#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>
#include <QStandardPaths>

namespace
{
QString copiesFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/panero/text-remote");
}

std::unique_ptr<QTemporaryDir> newFolder()
{
    QDir().mkpath(copiesFolder());
    // QTemporaryDir: readable by the user only
    return std::unique_ptr<QTemporaryDir>(new QTemporaryDir(copiesFolder() + QStringLiteral("/XXXXXX")));
}

QString safeName(const QUrl &url)
{
    QString name = url.fileName();
    name.replace(QLatin1Char('/'), QLatin1Char('_'));
    return name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..") ? QStringLiteral("file") : name;
}

QDateTime timeOf(const KIO::UDSEntry &entry)
{
    const qint64 seconds = entry.numberValue(KIO::UDSEntry::UDS_MODIFICATION_TIME, -1);
    return seconds < 0 ? QDateTime() : QDateTime::fromSecsSinceEpoch(seconds);
}
}

PaneroTextRemote::PaneroTextRemote(const QUrl &url, QObject *parent)
    : QObject(parent)
    , m_url(url)
    , m_folder(newFolder())
{
}

bool PaneroTextRemote::isRemote(const QString &address)
{
    static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]+:/"));
    return scheme.match(address).hasMatch() && !address.startsWith(QLatin1String("file:"), Qt::CaseInsensitive);
}

QString PaneroTextRemote::path() const
{
    return m_folder->filePath(safeName(m_url));
}

void PaneroTextRemote::fetch(qint64 limit, const std::function<void(Fetched, const QString &)> &done)
{
    if (!m_folder->isValid()) {
        done(Fetched::Failed, i18n("Panero cannot write in %1.", copiesFolder()));
        return;
    }
    auto *stat = KIO::stat(m_url, KIO::HideProgressInfo);
    connect(stat, &KJob::result, this, [this, stat, limit, done](KJob *) {
        if (stat->error()) {
            done(Fetched::Failed, stat->errorString());
            return;
        }
        const KIO::UDSEntry entry = stat->statResult();
        if (entry.isDir()) {
            done(Fetched::Failed, i18n("“%1” is a folder.", m_url.fileName()));
            return;
        }
        m_size = entry.numberValue(KIO::UDSEntry::UDS_SIZE, -1);
        m_changed = timeOf(entry);
        if (limit >= 0 && m_size > limit) {
            done(Fetched::Large, QString());
            return;
        }
        auto *get = KIO::file_copy(m_url, QUrl::fromLocalFile(path()), 0600, KIO::Overwrite | KIO::HideProgressInfo);
        connect(get, &KJob::result, this, [done](KJob *job) {
            done(job->error() ? Fetched::Failed : Fetched::Ok, job->error() ? job->errorString() : QString());
        });
    });
}

void PaneroTextRemote::changedMeanwhile(const std::function<void(bool)> &done)
{
    auto *stat = KIO::stat(m_url, KIO::HideProgressInfo);
    connect(stat, &KJob::result, this, [this, stat, done](KJob *) {
        if (stat->error()) {
            done(false); // sending says what is wrong
            return;
        }
        const KIO::UDSEntry entry = stat->statResult();
        const qint64 size = entry.numberValue(KIO::UDSEntry::UDS_SIZE, -1);
        const QDateTime changed = timeOf(entry);
        done((size >= 0 && m_size >= 0 && size != m_size) || (changed.isValid() && m_changed.isValid() && changed != m_changed));
    });
}

void PaneroTextRemote::remember(const std::function<void()> &then)
{
    auto *stat = KIO::stat(m_url, KIO::HideProgressInfo);
    connect(stat, &KJob::result, this, [this, stat, then](KJob *) {
        if (!stat->error()) {
            m_size = stat->statResult().numberValue(KIO::UDSEntry::UDS_SIZE, -1);
            m_changed = timeOf(stat->statResult());
        }
        then();
    });
}

void PaneroTextRemote::send(const std::function<void(const QString &)> &done)
{
    auto *put = KIO::file_copy(QUrl::fromLocalFile(path()), m_url, -1, KIO::Overwrite | KIO::HideProgressInfo);
    connect(put, &KJob::result, this, [this, done](KJob *job) {
        if (job->error()) {
            done(job->errorString());
            return;
        }
        remember([done]() {
            done(QString());
        });
    });
}

void PaneroTextRemote::restore(const QUrl &trashed, const QUrl &url, const std::function<void(const QString &)> &done)
{
    // the version there now: into the Trash by way of a copy here, so nothing is lost
    const std::shared_ptr<QTemporaryDir> folder(newFolder().release());
    const QString present = folder->filePath(safeName(url));
    auto *get = KIO::file_copy(url, QUrl::fromLocalFile(present), 0600, KIO::Overwrite | KIO::HideProgressInfo);
    QObject::connect(get, &KJob::result, qApp, [folder, present, trashed, url, done](KJob *job) {
        if (job->error()) {
            done(job->errorString());
            return;
        }
        PaneroTrashCopy::keep({present}, [folder, trashed, url, done](const QString &error) {
            if (!error.isEmpty()) {
                done(i18n("The present file could not be copied to the Trash first.") + QLatin1Char('\n') + error);
                return;
            }
            auto *put = KIO::file_copy(trashed, url, -1, KIO::Overwrite | KIO::HideProgressInfo);
            QObject::connect(put, &KJob::result, qApp, [folder, done](KJob *sent) {
                done(sent->error() ? sent->errorString() : QString());
            });
        });
    });
}

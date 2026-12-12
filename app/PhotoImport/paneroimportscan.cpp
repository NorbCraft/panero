/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimportscan.h"

#include <KIO/ListJob>

#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QStandardPaths>
#include <QtConcurrentRun>

#include <algorithm>

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

/// A phone has a few storages ("Internal shared storage", "SD card"); more is not a device.
const int maxStorages = 6;

QUrl child(const QUrl &folder, const QString &name)
{
    QUrl url = folder;
    QString path = url.path();
    if (!path.endsWith(QLatin1Char('/')))
        path += QLatin1Char('/');
    url.setPath(path + name);
    return url;
}
}

PaneroImportScan::PaneroImportScan(const QUrl &device, const QString &destination, QObject *parent)
    : QObject(parent)
    , m_device(device)
    , m_destination(destination)
{
}

PaneroImportScan::~PaneroImportScan()
{
    if (m_job)
        m_job->kill(KJob::Quietly);
}

QString PaneroImportScan::defaultDestination()
{
    const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return pictures.isEmpty() ? QDir::homePath() : pictures;
}

void PaneroImportScan::start()
{
    // 1. the device's top: DCIM, or the storages to look into
    auto *job = KIO::listDir(m_device, KIO::HideProgressInfo, false);
    m_job = job;
    connect(job, &KIO::ListJob::entries, this, [this](KIO::Job *, const KIO::UDSEntryList &entries) {
        for (const KIO::UDSEntry &entry : entries) {
            if (!entry.isDir())
                continue;
            const QString name = entry.stringValue(KIO::UDSEntry::UDS_NAME);
            if (name == QLatin1String(".") || name == QLatin1String(".."))
                continue;
            if (name.compare(QLatin1String("DCIM"), Qt::CaseInsensitive) == 0)
                m_dcim.append(child(m_device, name));
            else if (m_storages.size() < maxStorages)
                m_storages.append(child(m_device, name));
        }
    });
    connect(job, &KJob::result, this, [this](KJob *job) {
        if (job->error() || !m_dcim.isEmpty())
            m_storages.clear();
        listNext();
    });
}

void PaneroImportScan::listNext()
{
    // 2. a storage one level down ("Internal shared storage/DCIM")
    if (!m_storages.isEmpty()) {
        const QUrl storage = m_storages.takeFirst();
        auto *job = KIO::listDir(storage, KIO::HideProgressInfo, false);
        m_job = job;
        connect(job, &KIO::ListJob::entries, this, [this, storage](KIO::Job *, const KIO::UDSEntryList &entries) {
            for (const KIO::UDSEntry &entry : entries) {
                const QString name = entry.stringValue(KIO::UDSEntry::UDS_NAME);
                if (entry.isDir() && name.compare(QLatin1String("DCIM"), Qt::CaseInsensitive) == 0)
                    m_dcim.append(child(storage, name));
            }
        });
        connect(job, &KJob::result, this, &PaneroImportScan::listNext);
        return;
    }
    // 3. each camera folder with its subfolders, without hidden ones (.thumbnails)
    if (m_listing < m_dcim.size()) {
        const QUrl dcim = m_dcim.at(m_listing++);
        auto *job = KIO::listRecursive(dcim, KIO::HideProgressInfo, false);
        m_job = job;
        connect(job, &KIO::ListJob::entries, this, [this, dcim](KIO::Job *, const KIO::UDSEntryList &entries) {
            for (const KIO::UDSEntry &entry : entries) {
                if (entry.isDir() || entry.isLink())
                    continue;
                const QString relative = entry.stringValue(KIO::UDSEntry::UDS_NAME);
                const QString name = relative.section(QLatin1Char('/'), -1);
                const auto kind = PaneroImportRules::kindOf(name);
                if (kind == PaneroImportRules::Kind::None)
                    continue;
                PaneroImportItem item;
                item.url = child(dcim, relative);
                item.name = name;
                item.size = entry.numberValue(KIO::UDSEntry::UDS_SIZE, 0);
                const qint64 seconds = entry.numberValue(KIO::UDSEntry::UDS_MODIFICATION_TIME, -1);
                if (seconds > 0)
                    item.modified = QDateTime::fromSecsSinceEpoch(seconds);
                item.kind = kind;
                m_items.append(item);
            }
        });
        connect(job, &KJob::result, this, &PaneroImportScan::listNext);
        return;
    }
    conclude();
}

void PaneroImportScan::conclude()
{
    // 4. what was imported before, on a worker (the record and the month folders)
    auto *watcher = new QFutureWatcher<QVector<PaneroImportItem>>(this);
    connect(watcher, &QFutureWatcher<QVector<PaneroImportItem>>::finished, this, [this, watcher]() {
        m_items = watcher->result();
        m_finished = true;
        watcher->deleteLater();
        if (tracing()) {
            int imported = 0;
            for (const PaneroImportItem &item : qAsConst(m_items))
                imported += item.imported ? 1 : 0;
            qInfo("ui: import scan %s dcim=%d items=%d imported=%d", qPrintable(m_device.fileName()), int(m_dcim.size()), int(m_items.size()), imported);
        }
        Q_EMIT finished();
    });
    QVector<PaneroImportItem> items = m_items;
    const QString destination = m_destination;
    watcher->setFuture(QtConcurrent::run([items, destination]() mutable {
        markImported(items, destination);
        std::stable_sort(items.begin(), items.end(), [](const PaneroImportItem &a, const PaneroImportItem &b) {
            return a.modified > b.modified;
        });
        return items;
    }));
}

void PaneroImportScan::markImported(QVector<PaneroImportItem> &items, const QString &destination)
{
    const QSet<QString> record = PaneroImportRules::readRecord(PaneroImportRules::recordFile());
    const QDir root(destination);
    for (PaneroImportItem &item : items) {
        if (record.contains(PaneroImportRules::recordKey(item.name, item.size, item.modified))) {
            item.imported = true;
            continue;
        }
        const QString month = PaneroImportRules::monthFolder(item.modified);
        const QFileInfo there(root.filePath(month.isEmpty() ? item.name : month + QLatin1Char('/') + item.name));
        item.imported = there.isFile() && there.size() == item.size;
    }
}

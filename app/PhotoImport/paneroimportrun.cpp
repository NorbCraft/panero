/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimportrun.h"

#include "../Dialogs/paneromessage.h"
#include "../Dialogs/paneropopup.h"
#include "../ImageViewer/paneroimagemetadata.h"
#include "../JobMan/paneroactivity.h"
#include "../JobMan/paneroundo.h"
#include "../ToolKit/panerosafewriter.h"

#include <KIO/CopyJob>
#include <KIO/DeleteJob>
#include <KIO/FileCopyJob>
#include <KIO/TransferJob>
#include <KLocalizedString>

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPointer>
#include <QTemporaryFile>
#include <QTimer>
#include <QtConcurrentRun>

#include <atomic>
#include <memory>

namespace
{
bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

/// Files up to this size are compared by their hash, larger ones by their size.
const qint64 hashLimit = qint64(2) * 1024 * 1024 * 1024;
const qint64 chunkSize = qint64(1) << 20;

using Flag = std::shared_ptr<std::atomic_bool>;
using Counter = std::shared_ptr<std::atomic<qint64>>;

/// An empty hidden file in @p folder to copy into; empty when it could not be made.
QString makeStaged(const QString &folder)
{
    if (!QDir().mkpath(folder))
        return QString();
    const auto staged = PaneroSafeWriter::stage(folder, QStringLiteral(".panero-import-"));
    if (!staged->open())
        return QString();
    staged->setAutoRemove(false);
    const QString path = staged->fileName();
    staged->close();
    return path;
}

/// The hash of @p path; empty when it could not be read or @p cancelled.
QByteArray hashFile(const QString &path, const Flag &cancelled)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QByteArray();
    QCryptographicHash hash(QCryptographicHash::Sha1);
    while (!file.atEnd()) {
        if (*cancelled)
            return QByteArray();
        const QByteArray data = file.read(chunkSize);
        if (data.isEmpty() && file.error() != QFileDevice::NoError)
            return QByteArray();
        hash.addData(data);
    }
    return hash.result();
}

struct Placed {
    QString path; ///< the copy in its month folder
    QString createdFolder; ///< the month folder, when Panero made it
    QString refused; ///< why not
    bool cancelled = false;
};

/// The verified @p staged file into the month folder of its date taken, under a free name.
Placed place(const QString &staged, const PaneroImportItem &item, const QString &destination)
{
    Placed result;
    const auto refuse = [&result, &staged](const QString &why) {
        QFile::remove(staged);
        result.refused = why;
        return result;
    };
    QDateTime when;
    if (item.kind == PaneroImportRules::Kind::Photo)
        when = PaneroImageMetadata::read(staged).capture.clockTime;
    if (!when.isValid())
        when = item.modified;
    if (!when.isValid())
        when = QDateTime::currentDateTime();
    const QString folder = QDir(destination).filePath(PaneroImportRules::monthFolder(when));
    if (!QFileInfo(folder).isDir()) {
        if (!QDir().mkpath(folder))
            return refuse(i18n("the folder %1 could not be made", QDir(folder).dirName()));
        result.createdFolder = folder;
    }
    // the device's file date
    if (item.modified.isValid()) {
        QFile file(staged);
        if (file.open(QIODevice::ReadWrite)) {
            file.setFileTime(item.modified, QFileDevice::FileModificationTime);
            file.close();
        }
    }
    const QDir dir(folder);
    // QFile::rename never replaces a file; another program may take the name meanwhile
    for (int attempt = 0; attempt < 3; ++attempt) {
        const QString name = PaneroImportRules::freeName(item.name, [&dir](const QString &candidate) {
            return QFileInfo::exists(dir.filePath(candidate));
        });
        if (name.isEmpty())
            break;
        if (QFile::rename(staged, dir.filePath(name))) {
            PaneroSafeWriter::syncFolder(folder);
            result.path = dir.filePath(name);
            return result;
        }
    }
    return refuse(i18n("it could not be put into %1", dir.dirName()));
}

/// A device file Panero can read itself (a card, a phone through gvfs): one
/// pass that copies and hashes, then the copy read back and compared.
Placed copyLocal(const PaneroImportItem &item, const QString &destination, const Flag &cancelled, const Counter &bytes)
{
    Placed result;
    QFile source(item.url.toLocalFile());
    if (!source.open(QIODevice::ReadOnly)) {
        result.refused = i18n("it could not be read: %1", source.errorString());
        return result;
    }
    const QString staged = makeStaged(destination);
    if (staged.isEmpty()) {
        result.refused = i18n("Panero cannot write into %1", destination);
        return result;
    }
    QFile target(staged);
    if (!target.open(QIODevice::WriteOnly)) {
        QFile::remove(staged);
        result.refused = i18n("Panero cannot write into %1", destination);
        return result;
    }
    QCryptographicHash hash(QCryptographicHash::Sha1);
    qint64 copied = 0;
    while (!source.atEnd()) {
        if (*cancelled) {
            target.close();
            QFile::remove(staged);
            result.cancelled = true;
            return result;
        }
        const QByteArray data = source.read(chunkSize);
        if (data.isEmpty() && source.error() != QFileDevice::NoError) {
            target.close();
            QFile::remove(staged);
            result.refused = i18n("it could not be read: %1", source.errorString());
            return result;
        }
        if (target.write(data) != data.size()) {
            const QString why = target.errorString();
            target.close();
            QFile::remove(staged);
            result.refused = i18n("the copy could not be written: %1", why);
            return result;
        }
        hash.addData(data);
        copied += data.size();
        *bytes += data.size();
    }
    target.close();
    const auto fail = [&result, &staged](const QString &why) {
        QFile::remove(staged);
        result.refused = why;
        return result;
    };
    if (target.error() != QFileDevice::NoError || !PaneroSafeWriter::syncFile(staged))
        return fail(i18n("the copy could not be written to the disk"));
    if (copied != QFileInfo(staged).size() || (item.size > 0 && copied != item.size))
        return fail(i18n("the copy is not complete"));
    if (copied <= hashLimit && hashFile(staged, cancelled) != hash.result()) {
        if (*cancelled) {
            QFile::remove(staged);
            result.cancelled = true;
            return result;
        }
        return fail(i18n("the copy differs from the original"));
    }
    return place(staged, item, destination);
}

/// The copy made by KIO, compared with the device's bytes read again.
Placed verifyAndPlace(const QString &staged, const QByteArray &sourceHash, const PaneroImportItem &item, const QString &destination,
                      const Flag &cancelled)
{
    Placed result;
    const qint64 size = QFileInfo(staged).size();
    if (!PaneroSafeWriter::syncFile(staged) || (item.size > 0 && size != item.size)) {
        QFile::remove(staged);
        result.refused = i18n("the copy is not complete");
        return result;
    }
    if (!sourceHash.isEmpty() && hashFile(staged, cancelled) != sourceHash) {
        QFile::remove(staged);
        if (*cancelled)
            result.cancelled = true;
        else
            result.refused = i18n("the copy differs from the original");
        return result;
    }
    return place(staged, item, destination);
}

void undoImport(const QStringList &written, const QStringList &keys, const QStringList &folders)
{
    QList<QUrl> urls;
    for (const QString &file : written) {
        if (QFileInfo::exists(file))
            urls.append(QUrl::fromLocalFile(file));
    }
    const auto finish = [keys, folders](const QString &error, int moved) {
        int removed = 0;
        for (const QString &folder : folders)
            removed += QDir().rmdir(folder) ? 1 : 0; // only when nothing else is in it
        if (error.isEmpty())
            PaneroImportRules::removeFromRecord(PaneroImportRules::recordFile(), keys);
        if (tracing())
            qInfo("ui: import undone trashed=%d folders=%d%s", moved, removed, error.isEmpty() ? "" : " failed");
        if (!error.isEmpty())
            PaneroMessage::errorList(QApplication::activeWindow(), i18n("Undo could not move the imported files to the Trash:"), {error},
                                     i18n("Undo Import"));
    };
    if (urls.isEmpty()) {
        finish(QString(), 0);
        return;
    }
    auto *job = KIO::trash(urls, KIO::HideProgressInfo);
    QObject::connect(job, &KJob::result, qApp, [finish, urls](KJob *job) {
        finish(job->error() ? job->errorString() : QString(), job->error() ? 0 : int(urls.size()));
    });
}

QString countText(int photos, int videos)
{
    if (videos == 0)
        return i18np("%1 photo", "%1 photos", photos);
    if (photos == 0)
        return i18np("%1 video", "%1 videos", videos);
    return i18nc("@info 3 photos and 2 videos", "%1 and %2", i18np("%1 photo", "%1 photos", photos), i18np("%1 video", "%1 videos", videos));
}

/// The work; deletes itself when done.
class Run : public QObject
{
public:
    Run(QWidget *window, const QVector<PaneroImportItem> &items, const QString &destination, const QString &deviceName, bool deleteAfter,
        const std::function<void(const PaneroImportRun::Result &)> &done)
        : QObject(qApp)
        , m_window(window)
        , m_items(items)
        , m_destination(destination)
        , m_deviceName(deviceName)
        , m_deleteAfter(deleteAfter)
        , m_done(done)
        , m_cancelled(std::make_shared<std::atomic_bool>(false))
        , m_bytes(std::make_shared<std::atomic<qint64>>(0))
    {
        static int runs = 0;
        m_key = QStringLiteral("photo-import:%1").arg(++runs);
        for (const PaneroImportItem &item : items) {
            m_total += qMax<qint64>(0, item.size);
            (item.kind == PaneroImportRules::Kind::Video ? m_videos : m_photos) += 1;
        }
        m_progress.setInterval(250);
        connect(&m_progress, &QTimer::timeout, this, &Run::showProgress);
    }

    void start()
    {
        showProgress();
        m_progress.start();
        next();
    }

private:
    void showProgress()
    {
        PaneroActivityTransfer transfer;
        transfer.key = m_key;
        transfer.name = i18nc("@info Importing 12 photos from Pixel 7", "Importing %1 from %2", countText(m_photos, m_videos), m_deviceName);
        transfer.source = QStringLiteral("files");
        transfer.paths = i18n("From: %1\nTo: %2", m_deviceName, m_destination);
        transfer.current = m_index < m_items.size() ? m_items.at(m_index).name : QString();
        const qint64 done = m_bytes->load();
        transfer.done = done;
        transfer.total = m_total;
        transfer.percent = m_total > 0 ? int(100 * qMin(done, m_total) / m_total) : -1;
        transfer.filesDone = m_index;
        transfer.filesTotal = m_items.size();
        const auto cancelled = m_cancelled;
        QPointer<Run> self(this);
        transfer.cancel = [cancelled, self]() {
            *cancelled = true;
            if (self && self->m_job)
                self->m_job->kill(KJob::EmitResult);
        };
        PaneroActivity::self()->setTransfer(transfer);
    }

    void next()
    {
        if (*m_cancelled || m_index >= m_items.size()) {
            conclude();
            return;
        }
        const PaneroImportItem item = m_items.at(m_index);
        m_bytesBefore = m_bytes->load();
        if (item.url.isLocalFile())
            copyLocalFile(item);
        else
            copyThroughKio(item);
    }

    void finished(const Placed &placed)
    {
        const PaneroImportItem &item = m_items.at(m_index);
        if (!placed.path.isEmpty()) {
            m_result.written.append(placed.path);
            m_result.copied.append(m_index);
            m_keys.append(PaneroImportRules::recordKey(item.name, item.size, item.modified));
            if (!placed.createdFolder.isEmpty())
                m_folders.append(placed.createdFolder);
            if (tracing())
                qInfo("ui: import copied %s -> %s", qPrintable(item.name), qPrintable(QDir(m_destination).relativeFilePath(placed.path)));
        } else if (!placed.cancelled) {
            m_result.refused.append(i18nc("file name: reason", "%1: %2", item.name, placed.refused));
            if (tracing())
                qInfo("ui: import refused %s: %s", qPrintable(item.name), qPrintable(placed.refused));
        }
        // a file that was skipped still counts as done
        *m_bytes = m_bytesBefore + qMax<qint64>(0, item.size);
        ++m_index;
        next();
    }

    void copyLocalFile(const PaneroImportItem &item)
    {
        auto *watcher = new QFutureWatcher<Placed>(this);
        connect(watcher, &QFutureWatcher<Placed>::finished, this, [this, watcher]() {
            const Placed placed = watcher->result();
            watcher->deleteLater();
            finished(placed);
        });
        const QString destination = m_destination;
        const Flag cancelled = m_cancelled;
        const Counter bytes = m_bytes;
        watcher->setFuture(QtConcurrent::run([item, destination, cancelled, bytes]() {
            return copyLocal(item, destination, cancelled, bytes);
        }));
    }

    void copyThroughKio(const PaneroImportItem &item)
    {
        // the staged file is made on a worker: Pictures may be a slow drive
        auto *watcher = new QFutureWatcher<QString>(this);
        connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, item]() {
            const QString staged = watcher->result();
            watcher->deleteLater();
            if (staged.isEmpty()) {
                Placed placed;
                placed.refused = i18n("Panero cannot write into %1", m_destination);
                finished(placed);
                return;
            }
            auto *job = KIO::file_copy(item.url, QUrl::fromLocalFile(staged), -1, KIO::Overwrite | KIO::HideProgressInfo);
            m_job = job;
            const qint64 before = m_bytesBefore;
            const Counter bytes = m_bytes;
            connect(job, &KJob::processedAmountChanged, this, [before, bytes](KJob *, KJob::Unit unit, qulonglong amount) {
                if (unit == KJob::Bytes)
                    *bytes = before + qint64(amount);
            });
            connect(job, &KJob::result, this, [this, item, staged](KJob *job) {
                m_job = nullptr;
                if (job->error()) {
                    QFile::remove(staged);
                    Placed placed;
                    placed.cancelled = *m_cancelled;
                    placed.refused = job->errorString();
                    finished(placed);
                    return;
                }
                if (item.size > hashLimit) {
                    verifyOnWorker(staged, QByteArray(), item);
                    return;
                }
                // the device's bytes once more, hashed as they come
                auto hash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha1);
                auto *get = KIO::get(item.url, KIO::NoReload, KIO::HideProgressInfo);
                m_job = get;
                connect(get, &KIO::TransferJob::data, this, [hash](KIO::Job *, const QByteArray &data) {
                    hash->addData(data);
                });
                connect(get, &KJob::result, this, [this, item, staged, hash](KJob *job) {
                    m_job = nullptr;
                    if (job->error()) {
                        QFile::remove(staged);
                        Placed placed;
                        placed.cancelled = *m_cancelled;
                        placed.refused = i18n("it could not be read again to verify the copy");
                        finished(placed);
                        return;
                    }
                    verifyOnWorker(staged, hash->result(), item);
                });
            });
        });
        const QString destination = m_destination;
        watcher->setFuture(QtConcurrent::run([destination]() {
            return makeStaged(destination);
        }));
    }

    void verifyOnWorker(const QString &staged, const QByteArray &sourceHash, const PaneroImportItem &item)
    {
        auto *watcher = new QFutureWatcher<Placed>(this);
        connect(watcher, &QFutureWatcher<Placed>::finished, this, [this, watcher]() {
            const Placed placed = watcher->result();
            watcher->deleteLater();
            finished(placed);
        });
        const QString destination = m_destination;
        const Flag cancelled = m_cancelled;
        watcher->setFuture(QtConcurrent::run([staged, sourceHash, item, destination, cancelled]() {
            return verifyAndPlace(staged, sourceHash, item, destination, cancelled);
        }));
    }

    void conclude()
    {
        if (m_concluded)
            return;
        m_concluded = true;
        m_progress.stop();
        PaneroActivity::self()->removeTransfer(m_key);
        m_result.cancelled = *m_cancelled && m_index < m_items.size();
        const int written = int(m_result.written.size());
        if (tracing())
            qInfo("ui: import done copied=%d refused=%d%s", written, int(m_result.refused.size()), m_result.cancelled ? " cancelled" : "");

        int photos = 0;
        int videos = 0;
        for (int index : qAsConst(m_result.copied))
            (m_items.at(index).kind == PaneroImportRules::Kind::Video ? videos : photos) += 1;
        if (written > 0) {
            const QStringList files = m_result.written;
            const QStringList keys = m_keys;
            const QStringList folders = m_folders;
            const QString text = written == 1 ? i18nc("@action undo", "Und&o: Import %1", QFileInfo(files.first()).fileName())
                                               : i18nc("@action undo 12 photos", "Und&o: Import %1", countText(photos, videos));
            PaneroUndo::self()->recordCommand(text, [files, keys, folders]() {
                undoImport(files, keys, folders);
            });
        }

        PaneroActivityEntry entry;
        entry.action = PaneroActivityEntry::Copied;
        entry.name = written == 1 ? QFileInfo(m_result.written.first()).fileName() : countText(photos, videos);
        entry.multiple = written > 1;
        entry.source = QStringLiteral("files");
        entry.when = QDateTime::currentDateTime();
        entry.where = i18nc("history: folder", "to %1", QDir(m_destination).dirName());
        entry.show = QUrl::fromLocalFile(written == 1 ? m_result.written.first() : m_destination);
        entry.result = m_result.cancelled ? PaneroActivityEntry::Canceled : written == 0 ? PaneroActivityEntry::Failed : PaneroActivityEntry::Done;
        entry.detail = m_result.refused.join(QLatin1Char('\n'));
        PaneroActivity::self()->record(entry);

        if (!m_result.refused.isEmpty())
            PaneroMessage::errorList(m_window ? m_window.data() : QApplication::activeWindow(),
                                     i18np("This file was not imported:", "These files were not imported:", m_result.refused.size()), m_result.refused,
                                     i18n("Import"));

        // the record first: the next look at the device knows these
        const QStringList keys = m_keys;
        auto *watcher = new QFutureWatcher<void>(this);
        connect(watcher, &QFutureWatcher<void>::finished, this, [this, watcher, photos, videos]() {
            watcher->deleteLater();
            askDelete(photos, videos);
        });
        watcher->setFuture(QtConcurrent::run([keys]() {
            if (!keys.isEmpty())
                PaneroImportRules::addToRecord(PaneroImportRules::recordFile(), keys);
        }));
    }

    /// Deleting from the device: only when asked, only the verified copies, after Panero's question.
    void askDelete(int photos, int videos)
    {
        if (!m_deleteAfter || m_result.copied.isEmpty() || m_result.cancelled) {
            report();
            return;
        }
        QList<QUrl> urls;
        QStringList names;
        for (int index : qAsConst(m_result.copied)) {
            urls.append(m_items.at(index).url);
            names.append(m_items.at(index).name);
        }
        if (tracing())
            qInfo("ui: import asks delete from device items=%d", int(urls.size()));
        PaneroPopup popup(m_window ? m_window.data() : QApplication::activeWindow(), PaneroPopup::Danger,
                          i18nc("@title 12 photos", "Delete the %1 from %2?", countText(photos, videos), m_deviceName),
                          i18n("Their copies in %1 are complete and verified. The device has no Trash: this cannot be undone.",
                               QDir(m_destination).dirName()));
        popup.setItems(names);
        enum { Keep = 1, Delete };
        popup.addButton(i18n("&Keep on the Device"), QIcon(), Keep, PaneroPopup::Cancel);
        popup.addButton(i18n("&Delete from the Device"), QIcon::fromTheme(QStringLiteral("edit-delete")), Delete, PaneroPopup::Primary);
        popup.setDefaultResult(Keep);
        if (popup.run() != Delete) {
            if (tracing())
                qInfo("ui: import delete from device kept");
            report();
            return;
        }
        auto *job = KIO::del(urls, KIO::HideProgressInfo);
        connect(job, &KJob::result, this, [this, urls, photos, videos](KJob *job) {
            PaneroActivityEntry entry;
            entry.action = PaneroActivityEntry::Deleted;
            entry.name = countText(photos, videos);
            entry.multiple = urls.size() > 1;
            entry.source = QStringLiteral("files");
            entry.when = QDateTime::currentDateTime();
            entry.where = i18nc("history: device", "on %1", m_deviceName);
            entry.result = job->error() ? PaneroActivityEntry::Failed : PaneroActivityEntry::Done;
            entry.detail = job->error() ? job->errorString() : QString();
            PaneroActivity::self()->record(entry);
            // KIO stops at the first error: count what is gone
            int gone = 0;
            for (const QUrl &url : urls)
                gone += url.isLocalFile() && !QFileInfo::exists(url.toLocalFile()) ? 1 : 0;
            m_result.deleted = job->error() ? gone : int(urls.size());
            if (tracing())
                qInfo("ui: import deleted from device %d%s", m_result.deleted, job->error() ? " failed" : "");
            if (job->error())
                PaneroMessage::errorList(m_window ? m_window.data() : QApplication::activeWindow(),
                                         i18n("Not everything could be deleted from %1:", m_deviceName), {job->errorString()}, i18n("Import"));
            report();
        });
    }

    void report()
    {
        if (m_done)
            m_done(m_result);
        deleteLater();
    }

    QPointer<QWidget> m_window;
    const QVector<PaneroImportItem> m_items;
    const QString m_destination;
    const QString m_deviceName;
    const bool m_deleteAfter;
    const std::function<void(const PaneroImportRun::Result &)> m_done;
    Flag m_cancelled;
    Counter m_bytes;
    QString m_key;
    QTimer m_progress;
    QPointer<KJob> m_job;
    qint64 m_total = 0;
    qint64 m_bytesBefore = 0;
    int m_index = 0;
    int m_photos = 0;
    int m_videos = 0;
    bool m_concluded = false;
    PaneroImportRun::Result m_result;
    QStringList m_keys;
    QStringList m_folders;
};
}

void PaneroImportRun::start(QWidget *window, const QVector<PaneroImportItem> &items, const QString &destination, const QString &deviceName,
                            bool deleteAfter, const std::function<void(const Result &)> &done)
{
    if (items.isEmpty() || destination.isEmpty())
        return;
    if (tracing())
        qInfo("ui: import started items=%d into=%s delete=%s", int(items.size()), qPrintable(QDir(destination).dirName()), deleteAfter ? "ask" : "no");
    auto *run = new Run(window, items, destination, deviceName, deleteAfter, done);
    run->start();
}

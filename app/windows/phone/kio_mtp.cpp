/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// KIO's mtp:/ for Windows (D-077 W6): "mtp:/X300/Internal storage/DCIM/a.jpg", the addresses
// that KDE's worker has on Linux, so everything in Panero that knows them works here as well.

#include "panerophonetree.h"
#include "panerophonewpd.h"

#include <KIO/Global>
#include <KIO/Job>
#include <KIO/WorkerBase>
#include <KLocalizedString>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QTemporaryFile>

#include <map>

#include <qt_windows.h>

using Result = PaneroPhone::Result;

class PaneroMtpWorker : public KIO::WorkerBase
{
public:
    PaneroMtpWorker(const QByteArray &pool, const QByteArray &app)
        : WorkerBase("mtp", pool, app)
    {
    }

    KIO::WorkerResult listDir(const QUrl &url) override
    {
        const Place place = placeOf(url);
        if (place.phone.isEmpty()) {
            KIO::UDSEntryList entries;
            for (const auto &phone : PaneroPhoneWpd::phones())
                entries << folderEntry(phone.name, QStringLiteral("smartphone"));
            entries << folderEntry(QStringLiteral("."), QString());
            listEntries(entries);
            return KIO::WorkerResult::pass();
        }
        const bool storages = place.path.isEmpty();
        bool sent = false;
        const Result result = with(place, [&](PaneroPhoneTree &tree) {
            return tree.list(place.path, [&](const QVector<PaneroPhoneEntry> &found) {
                KIO::UDSEntryList entries;
                for (const PaneroPhoneEntry &entry : found)
                    entries << udsEntry(entry, storages);
                listEntries(entries);
                sent = true;
                return !wasKilled();
            });
        }, [&sent]() { return !sent; });
        if (result != Result::Done)
            return failed(result, url);
        listEntry(folderEntry(QStringLiteral("."), QString()));
        return KIO::WorkerResult::pass();
    }

    KIO::WorkerResult stat(const QUrl &url) override
    {
        const Place place = placeOf(url);
        if (place.phone.isEmpty()) {
            statEntry(folderEntry(QStringLiteral("."), QStringLiteral("smartphone")));
            return KIO::WorkerResult::pass();
        }
        PaneroPhoneEntry entry;
        const Result result = with(place, [&](PaneroPhoneTree &tree) { return tree.find(place.path, &entry); });
        if (result != Result::Done)
            return failed(result, url);
        if (place.path.isEmpty())
            statEntry(folderEntry(place.phone, QStringLiteral("smartphone")));
        else
            statEntry(udsEntry(entry, !place.path.contains(QLatin1Char('/'))));
        return KIO::WorkerResult::pass();
    }

    KIO::WorkerResult mimetype(const QUrl &url) override
    {
        PaneroPhoneEntry entry;
        const Place place = placeOf(url);
        const Result result = with(place, [&](PaneroPhoneTree &tree) { return tree.find(place.path, &entry); });
        if (result != Result::Done)
            return failed(result, url);
        mimeType(entry.folder ? QStringLiteral("inode/directory") : typeOf(entry.name));
        return KIO::WorkerResult::pass();
    }

    KIO::WorkerResult get(const QUrl &url) override
    {
        const Place place = placeOf(url);
        KIO::filesize_t sent = 0;
        const Result result = with(place, [&](PaneroPhoneTree &tree) {
            PaneroPhoneEntry entry;
            const Result found = tree.find(place.path, &entry);
            if (found != Result::Done)
                return found;
            if (entry.folder)
                return Result::Unsupported;
            mimeType(typeOf(entry.name));
            totalSize(KIO::filesize_t(entry.size));
            return tree.read(place.path, [&](const QByteArray &piece) {
                data(piece);
                sent += KIO::filesize_t(piece.size());
                processedSize(sent);
                return !wasKilled();
            });
        }, [&sent]() { return sent == 0; });
        if (result != Result::Done)
            return failed(result, url);
        data(QByteArray());
        return KIO::WorkerResult::pass();
    }

    KIO::WorkerResult put(const QUrl &url, int, KIO::JobFlags flags) override
    {
        // A phone wants to know the size before the first byte
        QTemporaryFile spool;
        if (!spool.open())
            return KIO::WorkerResult::fail(KIO::ERR_CANNOT_WRITE, spool.fileName());
        for (;;) {
            QByteArray piece;
            dataReq();
            const int got = readData(piece);
            if (got < 0)
                return KIO::WorkerResult::fail(KIO::ERR_CANNOT_READ, url.toDisplayString());
            if (got == 0)
                break;
            if (spool.write(piece) != piece.size())
                return KIO::WorkerResult::fail(KIO::ERR_DISK_FULL, spool.fileName());
        }
        spool.flush();
        spool.seek(0);
        return send(&spool, url, QDateTime::fromString(metaData(QStringLiteral("modified")), Qt::ISODate), flags);
    }

    KIO::WorkerResult copy(const QUrl &from, const QUrl &to, int, KIO::JobFlags flags) override
    {
        if (from.isLocalFile() && !to.isLocalFile()) {
            QFile file(from.toLocalFile());
            if (!file.open(QIODevice::ReadOnly))
                return KIO::WorkerResult::fail(file.exists() ? KIO::ERR_CANNOT_OPEN_FOR_READING : KIO::ERR_DOES_NOT_EXIST, file.fileName());
            return send(&file, to, QFileInfo(file).lastModified(), flags);
        }
        if (!from.isLocalFile() && to.isLocalFile())
            return fetch(from, to.toLocalFile(), flags);
        return KIO::WorkerResult::fail(KIO::ERR_UNSUPPORTED_ACTION, QString()); // (KIO reads and writes then)
    }

    KIO::WorkerResult mkdir(const QUrl &url, int) override
    {
        const Place place = placeOf(url);
        return answer(with(place, [&](PaneroPhoneTree &tree) { return tree.makeFolder(place.path); }), url, true);
    }

    KIO::WorkerResult del(const QUrl &url, bool) override
    {
        const Place place = placeOf(url);
        return answer(with(place, [&](PaneroPhoneTree &tree) { return tree.remove(place.path); }), url);
    }

    KIO::WorkerResult rename(const QUrl &from, const QUrl &to, KIO::JobFlags flags) override
    {
        const Place source = placeOf(from);
        const Place target = placeOf(to);
        if (source.phone != target.phone)
            return KIO::WorkerResult::fail(KIO::ERR_UNSUPPORTED_ACTION, QString());
        const Result result = with(source, [&](PaneroPhoneTree &tree) { return tree.rename(source.path, target.path, flags & KIO::Overwrite); });
        return answer(result, result == Result::Exists ? to : from);
    }

    KIO::WorkerResult fileSystemFreeSpace(const QUrl &url) override
    {
        const Place place = placeOf(url);
        PaneroPhoneEntry storage;
        const Result result = with(place, [&](PaneroPhoneTree &tree) { return tree.storage(place.path, &storage); });
        if (result != Result::Done || storage.capacity < 0 || storage.free < 0)
            return KIO::WorkerResult::fail(KIO::ERR_UNSUPPORTED_ACTION, QString());
        setMetaData(QStringLiteral("total"), QString::number(storage.capacity));
        setMetaData(QStringLiteral("available"), QString::number(storage.free));
        return KIO::WorkerResult::pass();
    }

private:
    struct Place {
        QString phone;
        QString path; ///< on the phone, without a slash at the start and the end
    };

    static Place placeOf(const QUrl &url)
    {
        const QStringList parts = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
        return Place{parts.value(0), parts.mid(1).join(QLatin1Char('/'))};
    }

    static QString typeOf(const QString &name)
    {
        return QMimeDatabase().mimeTypeForFile(name, QMimeDatabase::MatchExtension).name();
    }

    static KIO::UDSEntry folderEntry(const QString &name, const QString &icon)
    {
        KIO::UDSEntry entry;
        entry.fastInsert(KIO::UDSEntry::UDS_NAME, name);
        entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, S_IFDIR);
        entry.fastInsert(KIO::UDSEntry::UDS_ACCESS, 0755);
        entry.fastInsert(KIO::UDSEntry::UDS_MIME_TYPE, QStringLiteral("inode/directory"));
        if (!icon.isEmpty())
            entry.fastInsert(KIO::UDSEntry::UDS_ICON_NAME, icon);
        return entry;
    }

    static KIO::UDSEntry udsEntry(const PaneroPhoneEntry &file, bool storage)
    {
        if (file.folder) {
            KIO::UDSEntry entry = folderEntry(file.name, storage ? QStringLiteral("drive-removable-media") : QString());
            if (file.modified.isValid())
                entry.fastInsert(KIO::UDSEntry::UDS_MODIFICATION_TIME, file.modified.toSecsSinceEpoch());
            return entry;
        }
        KIO::UDSEntry entry;
        entry.fastInsert(KIO::UDSEntry::UDS_NAME, file.name);
        entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, S_IFREG);
        entry.fastInsert(KIO::UDSEntry::UDS_ACCESS, 0644);
        entry.fastInsert(KIO::UDSEntry::UDS_SIZE, file.size);
        if (file.modified.isValid())
            entry.fastInsert(KIO::UDSEntry::UDS_MODIFICATION_TIME, file.modified.toSecsSinceEpoch());
        entry.fastInsert(KIO::UDSEntry::UDS_MIME_TYPE, typeOf(file.name));
        return entry;
    }

    /// Runs @p work with the phone, which stays open. A phone that was plugged in again is opened
    /// again, once, when @p again allows it (nothing was sent yet).
    Result with(const Place &place, const std::function<Result(PaneroPhoneTree &)> &work, const std::function<bool()> &again = []() { return true; })
    {
        if (place.phone.isEmpty())
            return Result::Denied;
        Result result = Result::Gone;
        for (int turn = 0; turn < 2; ++turn) {
            auto known = m_phones.find(place.phone);
            const bool fresh = known == m_phones.end();
            if (fresh) {
                QString id;
                for (const auto &phone : PaneroPhoneWpd::phones()) {
                    if (phone.name == place.phone)
                        id = phone.id;
                }
                if (id.isEmpty())
                    return Result::NotFound;
                std::unique_ptr<PaneroPhone> phone = PaneroPhoneWpd::open(id, &result);
                if (!phone)
                    return result;
                known = m_phones.emplace(place.phone, std::unique_ptr<PaneroPhoneTree>(new PaneroPhoneTree(std::move(phone)))).first;
            }
            result = work(*known->second);
            if (result != Result::Gone && result != Result::Locked)
                return result;
            m_phones.erase(place.phone);
            if (fresh || !again())
                return result;
        }
        return result;
    }

    KIO::WorkerResult send(QIODevice *file, const QUrl &to, const QDateTime &modified, KIO::JobFlags flags)
    {
        const Place place = placeOf(to);
        const qint64 size = file->size();
        totalSize(KIO::filesize_t(size));
        qint64 sent = 0;
        bool unread = false;
        const Result result = with(place, [&](PaneroPhoneTree &tree) {
            return tree.write(place.path, size, modified, flags & KIO::Overwrite, [&](QByteArray *piece) {
                *piece = file->read(1024 * 1024);
                unread = piece->isEmpty() && sent < size;
                sent += piece->size();
                processedSize(KIO::filesize_t(sent));
                return !unread && !wasKilled();
            });
        }, [&sent]() { return sent == 0; });
        if (unread)
            return KIO::WorkerResult::fail(KIO::ERR_CANNOT_READ, QString());
        return answer(result, to);
    }

    KIO::WorkerResult fetch(const QUrl &from, const QString &to, KIO::JobFlags flags)
    {
        const QFileInfo there(to);
        if (there.isDir())
            return KIO::WorkerResult::fail(KIO::ERR_DIR_ALREADY_EXIST, to);
        if (there.exists() && !(flags & KIO::Overwrite))
            return KIO::WorkerResult::fail(KIO::ERR_FILE_ALREADY_EXIST, to);
        // under another name until it is complete, as KIO's own copies
        QFile part(to + QStringLiteral(".part"));
        if (!part.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return KIO::WorkerResult::fail(KIO::ERR_CANNOT_OPEN_FOR_WRITING, part.fileName());
        const Place place = placeOf(from);
        qint64 got = 0;
        bool full = false;
        PaneroPhoneEntry entry;
        const Result result = with(place, [&](PaneroPhoneTree &tree) {
            const Result found = tree.find(place.path, &entry);
            if (found != Result::Done)
                return found;
            totalSize(KIO::filesize_t(entry.size));
            return tree.read(place.path, [&](const QByteArray &piece) {
                full = part.write(piece) != piece.size();
                got += piece.size();
                processedSize(KIO::filesize_t(got));
                return !full && !wasKilled();
            });
        }, [&got]() { return got == 0; });
        full = full || !part.flush();
        if (result == Result::Done && !full && entry.modified.isValid())
            part.setFileTime(entry.modified, QFileDevice::FileModificationTime);
        part.close();
        if (full || result != Result::Done) {
            part.remove();
            return full ? KIO::WorkerResult::fail(KIO::ERR_DISK_FULL, to) : failed(result, from);
        }
        const auto name = [](const QString &path) { return QDir::toNativeSeparators(path).toStdWString(); };
        if (!MoveFileExW(name(part.fileName()).c_str(), name(to).c_str(), flags & KIO::Overwrite ? MOVEFILE_REPLACE_EXISTING : 0)) {
            const DWORD why = GetLastError();
            part.remove();
            return KIO::WorkerResult::fail(why == ERROR_FILE_EXISTS || why == ERROR_ALREADY_EXISTS ? KIO::ERR_FILE_ALREADY_EXIST : KIO::ERR_CANNOT_RENAME_PARTIAL, to);
        }
        return KIO::WorkerResult::pass();
    }

    static KIO::WorkerResult answer(Result result, const QUrl &url, bool folder = false)
    {
        return result == Result::Done ? KIO::WorkerResult::pass() : failed(result, url, folder);
    }

    static KIO::WorkerResult failed(Result result, const QUrl &url, bool folder = false)
    {
        const QString name = url.toDisplayString(QUrl::PreferLocalFile);
        const QString phone = placeOf(url).phone;
        switch (result) {
        case Result::Done:
            break;
        case Result::Cancelled:
            return KIO::WorkerResult::fail(KIO::ERR_USER_CANCELED, name);
        case Result::Gone:
            return KIO::WorkerResult::fail(KIO::ERR_SLAVE_DEFINED, i18n("%1 does not answer any more. Look at its cable, unlock it and try again.", phone));
        case Result::Locked:
            return KIO::WorkerResult::fail(KIO::ERR_SLAVE_DEFINED,
                                           i18n("%1 shows no files. Unlock it and choose \"File transfer\" in its USB notification (iPhone: tap Trust), "
                                                "then try again.", phone));
        case Result::NotFound:
            return KIO::WorkerResult::fail(KIO::ERR_DOES_NOT_EXIST, name);
        case Result::Exists:
            return KIO::WorkerResult::fail(folder ? KIO::ERR_DIR_ALREADY_EXIST : KIO::ERR_FILE_ALREADY_EXIST, name);
        case Result::Denied:
            return KIO::WorkerResult::fail(KIO::ERR_ACCESS_DENIED, name);
        case Result::Full:
            return KIO::WorkerResult::fail(KIO::ERR_DISK_FULL, name);
        case Result::Unsupported:
            return KIO::WorkerResult::fail(KIO::ERR_UNSUPPORTED_ACTION, i18n("%1 does not offer this.", phone));
        case Result::Failed:
            break;
        }
        return KIO::WorkerResult::fail(KIO::ERR_SLAVE_DEFINED, i18n("%1 did not finish it: %2", phone, name));
    }

    PaneroPhoneWpd::ComReady m_com; // (before the phones, which need it to their end)
    std::map<QString, std::unique_ptr<PaneroPhoneTree>> m_phones;
};

class PaneroMtpPlugin : public QObject
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.kde.kio.worker.mtp" FILE "mtp.json")
};

extern "C" int Q_DECL_EXPORT kdemain(int argc, char **argv)
{
    if (argc != 4)
        return -1;
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kio_mtp"));
    KLocalizedString::setApplicationDomain("panero");
    PaneroMtpWorker worker(argv[2], argv[3]);
    worker.dispatchLoop();
    return 0;
}

#include "kio_mtp.moc"

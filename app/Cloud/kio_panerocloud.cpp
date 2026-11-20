/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <gio/gio.h>

#include "panerosystemcloud.h"

#include <algorithm>
#include <memory>
#include <sys/stat.h>

#include <QCoreApplication>
#include <QMimeDatabase>
#include <QSet>

#include <KIO/Global>
#include <KIO/SlaveBase>
#include <KIO/UDSEntry>

class PaneroCloudPlugin : public QObject
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.kde.kio.slave.panerocloud" FILE "kio_panerocloud.json")
};

namespace
{
// The worker only reads through GIO. Returning UDS_LOCAL_PATH or redirecting
// to the underlying GVfs URL would let KIO bypass its read-only protocol.
constexpr char Attributes[] = G_FILE_ATTRIBUTE_STANDARD_NAME "," G_FILE_ATTRIBUTE_STANDARD_DISPLAY_NAME ","
    G_FILE_ATTRIBUTE_STANDARD_TYPE "," G_FILE_ATTRIBUTE_STANDARD_SIZE "," G_FILE_ATTRIBUTE_TIME_MODIFIED;

template<typename T>
using GObjectPtr = std::unique_ptr<T, decltype(&g_object_unref)>;

QString safeDisplayName(const QString &name, const QString &fallback)
{
    if (name.isEmpty() || name == QLatin1String(".") || name == QLatin1String(".."))
        return fallback;
    QString safe = name;
    return safe.replace(QLatin1Char('/'), QChar(0x2215));
}

KIO::UDSEntry toEntry(const QString &name, const QUrl &url, GFileInfo *info = nullptr)
{
    const bool directory = !info || g_file_info_get_file_type(info) == G_FILE_TYPE_DIRECTORY;
    KIO::UDSEntry entry;
    entry.fastInsert(KIO::UDSEntry::UDS_NAME, name);
    entry.fastInsert(KIO::UDSEntry::UDS_URL, url.toString(QUrl::FullyEncoded));
    entry.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, directory ? S_IFDIR : S_IFREG);
    // Let the local destination use its default permissions when copying out.
    if (info) {
        if (!directory && g_file_info_has_attribute(info, G_FILE_ATTRIBUTE_STANDARD_SIZE))
            entry.fastInsert(KIO::UDSEntry::UDS_SIZE, g_file_info_get_size(info));
        if (g_file_info_has_attribute(info, G_FILE_ATTRIBUTE_TIME_MODIFIED))
            entry.fastInsert(KIO::UDSEntry::UDS_MODIFICATION_TIME,
                             g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_TIME_MODIFIED));
    }
    return entry;
}

void makeNamesUnique(KIO::UDSEntryList &entries)
{
    // Google Drive allows duplicates. Keep the actual provider identity in
    // UDS_URL, and give each panel row a distinct, predictable readable name.
    std::sort(entries.begin(), entries.end(), [](const KIO::UDSEntry &a, const KIO::UDSEntry &b) {
        return a.stringValue(KIO::UDSEntry::UDS_URL) < b.stringValue(KIO::UDSEntry::UDS_URL);
    });
    QSet<QString> used;
    for (auto &entry : entries) {
        const QString original = entry.stringValue(KIO::UDSEntry::UDS_NAME);
        QString name = original;
        for (int n = 2; used.contains(name); ++n)
            name = QStringLiteral("%1 (%2)").arg(original).arg(n);
        used.insert(name);
        entry.replace(KIO::UDSEntry::UDS_NAME, name);
    }
}

bool supportedType(GFileInfo *info)
{
    const auto type = g_file_info_get_file_type(info);
    return type == G_FILE_TYPE_DIRECTORY || type == G_FILE_TYPE_REGULAR;
}

class CloudWorker : public KIO::SlaveBase
{
public:
    CloudWorker(const QByteArray &pool, const QByteArray &app) : SlaveBase("panerocloud", pool, app) {}

    void listDir(const QUrl &url) override
    {
        QStringList parts;
        if (!checkedPath(url, parts))
            return;
        const auto drives = mountedDrives();
        KIO::UDSEntryList entries;
        if (parts.isEmpty()) {
            for (const auto &drive : drives)
                entries.append(toEntry(safeDisplayName(drive.label, drive.url.fileName()), drive.url));
        } else {
            auto directory = findFile(parts, drives, url);
            if (!directory)
                return;
            GError *failure = nullptr;
            GObjectPtr<GFileEnumerator> files(
                g_file_enumerate_children(directory.get(), Attributes, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, &failure),
                g_object_unref);
            if (!files) {
                reportError(failure, url, KIO::ERR_CANNOT_ENTER_DIRECTORY);
                return;
            }
            while (!wasKilled()) {
                GObjectPtr<GFileInfo> info(g_file_enumerator_next_file(files.get(), nullptr, &failure), g_object_unref);
                if (!info)
                    break;
                const QString id = QString::fromUtf8(g_file_info_get_name(info.get()));
                const QUrl child = PaneroSystemCloud::childUrl(url, id);
                if (!child.isValid() || !supportedType(info.get()))
                    continue;
                const QString name = safeDisplayName(QString::fromUtf8(g_file_info_get_display_name(info.get())), id);
                entries.append(toEntry(name, child, info.get()));
            }
            if (failure || wasKilled()) {
                reportError(failure, url, wasKilled() ? KIO::ERR_USER_CANCELED : KIO::ERR_COULD_NOT_READ);
                return;
            }
        }
        makeNamesUnique(entries);
        listEntries(entries);
        finished();
    }

    void stat(const QUrl &url) override
    {
        QStringList parts;
        if (!checkedPath(url, parts))
            return;
        if (parts.isEmpty()) {
            statEntry(toEntry(QStringLiteral("."), url));
        } else {
            const auto drives = mountedDrives();
            auto file = findFile(parts, drives, url);
            if (!file)
                return;
            auto info = query(file.get(), url);
            if (!info)
                return;
            const QString display = parts.size() == 1
                ? driveFor(parts.first(), drives)->label
                : QString::fromUtf8(g_file_info_get_display_name(info.get()));
            statEntry(toEntry(safeDisplayName(display, parts.last()), url, info.get()));
        }
        finished();
    }

    void get(const QUrl &url) override
    {
        QStringList parts;
        if (!checkedPath(url, parts))
            return;
        if (parts.isEmpty()) {
            error(KIO::ERR_IS_DIRECTORY, url.toDisplayString());
            return;
        }
        auto file = findFile(parts, mountedDrives(), url);
        if (!file)
            return;
        auto info = query(file.get(), url);
        if (!info)
            return;
        if (g_file_info_get_file_type(info.get()) != G_FILE_TYPE_REGULAR) {
            error(KIO::ERR_IS_DIRECTORY, url.toDisplayString());
            return;
        }
        GError *failure = nullptr;
        GObjectPtr<GFileInputStream> stream(g_file_read(file.get(), nullptr, &failure), g_object_unref);
        if (!stream) {
            reportError(failure, url, KIO::ERR_COULD_NOT_READ);
            return;
        }
        char buffer[64 * 1024];
        gssize count = g_input_stream_read(G_INPUT_STREAM(stream.get()), buffer, sizeof(buffer), nullptr, &failure);
        if (count < 0) {
            reportError(failure, url, KIO::ERR_COULD_NOT_READ);
            return;
        }
        const QString name = QString::fromUtf8(g_file_info_get_display_name(info.get()));
        mimeType(QMimeDatabase().mimeTypeForFileNameAndData(name, QByteArray::fromRawData(buffer, static_cast<int>(count))).name());
        if (g_file_info_has_attribute(info.get(), G_FILE_ATTRIBUTE_STANDARD_SIZE))
            totalSize(g_file_info_get_size(info.get()));
        KIO::filesize_t transferred = 0;
        while (count > 0 && !wasKilled()) {
            data(QByteArray::fromRawData(buffer, static_cast<int>(count)));
            transferred += static_cast<KIO::filesize_t>(count);
            processedSize(transferred);
            count = g_input_stream_read(G_INPUT_STREAM(stream.get()), buffer, sizeof(buffer), nullptr, &failure);
        }
        if (count < 0 || wasKilled()) {
            reportError(failure, url, wasKilled() ? KIO::ERR_USER_CANCELED : KIO::ERR_COULD_NOT_READ);
            return;
        }
        data(QByteArray());
        finished();
    }

private:
    QList<PaneroSystemCloud::Drive> mountedDrives()
    {
        // Worker dispatch is owned by KIO. Deliver any queued GIO mount
        // notifications before resolving an opaque URL again.
        while (g_main_context_iteration(nullptr, false)) {}
        return m_cloud.mountedDrives();
    }

    bool checkedPath(const QUrl &url, QStringList &parts)
    {
        if (PaneroSystemCloud::pathParts(url, parts))
            return true;
        error(KIO::ERR_MALFORMED_URL, url.toDisplayString());
        return false;
    }

    static const PaneroSystemCloud::Drive *driveFor(const QString &id, const QList<PaneroSystemCloud::Drive> &drives)
    {
        const auto drive = std::find_if(drives.cbegin(), drives.cend(), [&id](const PaneroSystemCloud::Drive &candidate) {
            return candidate.url.fileName() == id;
        });
        return drive == drives.cend() ? nullptr : &*drive;
    }

    GObjectPtr<GFile> findFile(const QStringList &parts, const QList<PaneroSystemCloud::Drive> &drives, const QUrl &url)
    {
        GObjectPtr<GFile> file(nullptr, g_object_unref);
        const auto *drive = driveFor(parts.first(), drives);
        if (!drive) {
            error(KIO::ERR_DOES_NOT_EXIST, url.toDisplayString());
            return file;
        }
        file.reset(g_file_new_for_uri(drive->gioUri.constData()));
        for (int i = 1; i < parts.size(); ++i)
            file.reset(g_file_get_child(file.get(), parts.at(i).toUtf8().constData()));
        return file;
    }

    GObjectPtr<GFileInfo> query(GFile *file, const QUrl &url)
    {
        GError *failure = nullptr;
        GObjectPtr<GFileInfo> info(
            g_file_query_info(file, Attributes, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, &failure), g_object_unref);
        if (!info) {
            reportError(failure, url, KIO::ERR_COULD_NOT_READ);
        } else if (!supportedType(info.get())) {
            error(KIO::ERR_UNSUPPORTED_ACTION, url.toDisplayString());
            info.reset();
        }
        return info;
    }

    void reportError(GError *failure, const QUrl &url, int fallback)
    {
        if (g_error_matches(failure, G_IO_ERROR, G_IO_ERROR_NOT_FOUND)
            || g_error_matches(failure, G_IO_ERROR, G_IO_ERROR_NOT_MOUNTED)) {
            fallback = KIO::ERR_DOES_NOT_EXIST;
        } else if (g_error_matches(failure, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED)) {
            fallback = KIO::ERR_ACCESS_DENIED;
        }
        g_clear_error(&failure);
        error(fallback, url.toDisplayString());
    }

    PaneroSystemCloud m_cloud;
};
}

extern "C" Q_DECL_EXPORT int kdemain(int argc, char **argv)
{
    if (argc != 4)
        return 1;
    QCoreApplication app(argc, argv);
    CloudWorker worker(argv[2], argv[3]);
    worker.dispatchLoop();
    return 0;
}

#include "kio_panerocloud.moc"

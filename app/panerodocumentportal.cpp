/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerodocumentportal.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QVariantMap>

#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <unistd.h>

namespace
{
const QString Service = QStringLiteral("org.freedesktop.portal.Documents");
const QString Path = QStringLiteral("/org/freedesktop/portal/documents");
const QString Transfer = QStringLiteral("org.freedesktop.portal.FileTransfer");

/// A handle to each file without opening its contents (no download from a cloud drive;
/// the receiver reads it only if it uses the file). Files that are not there are left out.
QList<QDBusUnixFileDescriptor> handles(const QStringList &paths)
{
    qDBusRegisterMetaType<QList<QDBusUnixFileDescriptor>>();
    QList<QDBusUnixFileDescriptor> fds;
    for (const QString &path : paths) {
        const int fd = ::open(QFile::encodeName(path).constData(), O_PATH | O_CLOEXEC);
        if (fd < 0) {
            qWarning() << "Panero portal: cannot open" << path << strerror(errno);
            continue;
        }
        fds << QDBusUnixFileDescriptor(fd); // dup()s the descriptor
        ::close(fd);
    }
    return fds;
}
}

namespace PaneroDocumentPortal
{
bool isAvailable()
{
    static const bool available = []() {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (!bus.isConnected() || !bus.interface())
            return false;
        if (bus.interface()->isServiceRegistered(Service))
            return true;
        const QDBusReply<QStringList> names = bus.interface()->call(QStringLiteral("ListActivatableNames"));
        return names.isValid() && names.value().contains(Service);
    }();
    return available;
}

QString startTransfer(const QStringList &paths)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    // read-only; kept for several reads (PaneroPortalMimeData's comment)
    QDBusMessage start = QDBusMessage::createMethodCall(Service, Path, Transfer, QStringLiteral("StartTransfer"));
    start << QVariantMap{{QStringLiteral("writable"), false}, {QStringLiteral("autostop"), false}};
    const QDBusReply<QString> key = bus.call(start, QDBus::Block, 5000);
    if (!key.isValid() || key.value().isEmpty()) {
        qWarning() << "Panero portal: FileTransfer unavailable:" << key.error().message();
        return QString();
    }
    int accepted = 0;
    for (int from = 0; from < paths.size(); from += FilesPerMessage) {
        const QList<QDBusUnixFileDescriptor> fds = handles(paths.mid(from, FilesPerMessage));
        if (fds.isEmpty())
            continue;
        QDBusMessage add = QDBusMessage::createMethodCall(Service, Path, Transfer, QStringLiteral("AddFiles"));
        add << key.value() << QVariant::fromValue(fds) << QVariantMap();
        // a cloud drive may take a while to answer the portal's lookups
        const QDBusMessage added = bus.call(add, QDBus::Block, 120000);
        if (added.type() != QDBusMessage::ReplyMessage) {
            qWarning() << "Panero portal: the files were not accepted:" << added.errorMessage();
            accepted = 0;
            break;
        }
        accepted += fds.size();
    }
    if (accepted > 0)
        return key.value();
    stopTransfer(key.value());
    return QString();
}

void stopTransfer(const QString &key)
{
    QDBusMessage stop = QDBusMessage::createMethodCall(Service, Path, Transfer, QStringLiteral("StopTransfer"));
    stop << key;
    QDBusConnection::sessionBus().call(stop, QDBus::NoBlock);
}

QStringList forFlatpak(const QString &appId, const QStringList &files, QString *error)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    QStringList ids;
    QByteArray mount;
    for (int from = 0; from < files.size(); from += FilesPerMessage) {
        const QStringList group = files.mid(from, FilesPerMessage);
        const QList<QDBusUnixFileDescriptor> fds = handles(group);
        if (fds.size() != group.size())
            return {};
        QDBusMessage add = QDBusMessage::createMethodCall(Service, Path, Service, QStringLiteral("AddFull"));
        // 1: the same entry for a file added before; 4: only for files the Flatpak cannot read
        add << QVariant::fromValue(fds) << uint(1 | 4) << appId << QStringList{QStringLiteral("read")};
        const QDBusMessage reply = bus.call(add, QDBus::Block, 30000);
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 2) {
            if (error)
                *error = reply.errorMessage();
            return {};
        }
        ids << qdbus_cast<QStringList>(reply.arguments().at(0));
        mount = qdbus_cast<QVariantMap>(reply.arguments().at(1)).value(QStringLiteral("mountpoint")).toByteArray();
    }
    if (mount.isEmpty()) {
        const QDBusMessage point = bus.call(QDBusMessage::createMethodCall(Service, Path, Service, QStringLiteral("GetMountPoint")), QDBus::Block, 5000);
        if (point.type() == QDBusMessage::ReplyMessage && !point.arguments().isEmpty())
            mount = point.arguments().constFirst().toByteArray();
    }
    while (mount.endsWith('\0'))
        mount.chop(1);
    if (ids.size() != files.size() || mount.isEmpty())
        return {};
    QStringList seen;
    for (int i = 0; i < files.size(); ++i)
        seen << (ids.at(i).isEmpty() ? files.at(i) : QFile::decodeName(mount) + QLatin1Char('/') + ids.at(i) + QLatin1Char('/') + QFileInfo(files.at(i)).fileName());
    return seen;
}
}

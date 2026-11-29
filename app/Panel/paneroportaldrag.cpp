/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroportaldrag.h"

#include <QMimeData>

#ifndef Q_OS_WIN
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QFile>
#include <QVariantMap>
#include <QtConcurrent/QtConcurrentRun>
#include <QDebug>

#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <unistd.h>

namespace
{
const QString Service = QStringLiteral("org.freedesktop.portal.Documents");
const QString Path = QStringLiteral("/org/freedesktop/portal/documents");
const QString Interface = QStringLiteral("org.freedesktop.portal.FileTransfer");
} // namespace

QString PaneroPortalDrag::addFiles(QMimeData *mimeData, const QList<QUrl> &urls, QFuture<bool> *registered)
{
    QStringList paths;
    for (const QUrl &url : urls) {
        if (url.isLocalFile())
            paths << url.toLocalFile();
    }
    if (paths.isEmpty() || !mimeData)
        return QString();
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qWarning() << "Panero drag: no session bus, files are offered as paths only";
        return QString();
    }

    // read-only; the transfer ends once the receiver has taken the files.
    // No "is the service running" check: the call starts the document portal
    // if it is not running yet (D-bus activation).
    QDBusMessage start = QDBusMessage::createMethodCall(Service, Path, Interface, QStringLiteral("StartTransfer"));
    start << QVariantMap{{QStringLiteral("writable"), false}, {QStringLiteral("autostop"), true}};
    const QDBusReply<QString> key = bus.call(start, QDBus::Block, 3000);
    if (!key.isValid() || key.value().isEmpty()) {
        qWarning() << "Panero drag: FileTransfer portal unavailable:" << key.error().message();
        return QString();
    }
    mimeData->setData(QString::fromLatin1(MimeType), key.value().toUtf8());

    const QString transfer = key.value();
    QFuture<bool> future = QtConcurrent::run([paths, transfer]() -> bool {
        // O_PATH: a handle to the file without opening its contents (no download
        // from a cloud drive; the receiver reads it only if it uses the file)
        qDBusRegisterMetaType<QList<QDBusUnixFileDescriptor>>();
        QList<QDBusUnixFileDescriptor> fds;
        for (const QString &path : paths) {
            const int fd = ::open(QFile::encodeName(path).constData(), O_PATH | O_CLOEXEC);
            if (fd < 0) {
                qWarning() << "Panero drag: cannot open" << path << "for the portal:" << strerror(errno);
                continue;
            }
            fds << QDBusUnixFileDescriptor(fd); // dup()s the descriptor
            ::close(fd);
        }
        if (fds.isEmpty())
            return false;
        QDBusMessage add = QDBusMessage::createMethodCall(Service, Path, Interface, QStringLiteral("AddFiles"));
        add << transfer << QVariant::fromValue(fds) << QVariantMap();
        // a cloud drive may take a while to answer the portal's lookups
        const QDBusMessage added = QDBusConnection::sessionBus().call(add, QDBus::Block, 120000);
        if (added.type() == QDBusMessage::ErrorMessage) {
            qWarning() << "Panero drag: the portal did not accept the files:" << added.errorMessage();
            return false;
        }
        return true;
    });
    if (registered)
        *registered = future;
    return transfer;
}
#else
QString PaneroPortalDrag::addFiles(QMimeData *, const QList<QUrl> &, QFuture<bool> *)
{
    return QString(); // Windows: every application can read the dragged paths
}
#endif

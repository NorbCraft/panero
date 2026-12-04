/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroportaldrag.h"

#include <QCoreApplication>
#include <QDebug>
#include <QMutex>
#include <QTimer>
#include <QWaitCondition>

#ifndef Q_OS_WIN
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QFile>
#include <QThreadPool>
#include <QVariantMap>
#include <QtConcurrent/QtConcurrentRun>

#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <unistd.h>
#endif

struct PaneroPortalMimeData::State {
    QMutex mutex;
    QWaitCondition ready;
    bool done = false;
    QString key; ///< empty: the portal refused the files
};

#ifndef Q_OS_WIN
namespace
{
const QString Service = QStringLiteral("org.freedesktop.portal.Documents");
const QString Path = QStringLiteral("/org/freedesktop/portal/documents");
const QString Interface = QStringLiteral("org.freedesktop.portal.FileTransfer");
constexpr int KeepTransferMs = 60000; // a receiver may still read the files after the drop

/// The document portal runs or can be started (asked once).
bool portalAvailable()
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

/// Its own threads: the global pool may be busy with thumbnails, and a drop
/// must not wait behind them.
QThreadPool *registrationPool()
{
    static QThreadPool *pool = []() {
        auto *p = new QThreadPool(qApp);
        p->setMaxThreadCount(2);
        return p;
    }();
    return pool;
}

QString registerFiles(const QStringList &paths)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    // read-only; kept for several reads (see the class comment)
    QDBusMessage start = QDBusMessage::createMethodCall(Service, Path, Interface, QStringLiteral("StartTransfer"));
    start << QVariantMap{{QStringLiteral("writable"), false}, {QStringLiteral("autostop"), false}};
    const QDBusReply<QString> key = bus.call(start, QDBus::Block, 5000);
    if (!key.isValid() || key.value().isEmpty()) {
        qWarning() << "Panero drag: FileTransfer portal unavailable:" << key.error().message();
        return QString();
    }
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
    QDBusMessage add = QDBusMessage::createMethodCall(Service, Path, Interface, QStringLiteral("AddFiles"));
    add << key.value() << QVariant::fromValue(fds) << QVariantMap();
    // a cloud drive may take a while to answer the portal's lookups
    const QDBusMessage added = fds.isEmpty() ? QDBusMessage() : bus.call(add, QDBus::Block, 120000);
    if (fds.isEmpty() || added.type() == QDBusMessage::ErrorMessage) {
        qWarning() << "Panero drag: the portal did not accept the files:" << added.errorMessage();
        QDBusMessage stop = QDBusMessage::createMethodCall(Service, Path, Interface, QStringLiteral("StopTransfer"));
        stop << key.value();
        bus.call(stop, QDBus::NoBlock);
        return QString();
    }
    return key.value();
}
} // namespace
#endif

PaneroPortalMimeData::PaneroPortalMimeData(const QList<QUrl> &urls)
{
    setUrls(urls);
#ifndef Q_OS_WIN
    QStringList paths;
    for (const QUrl &url : urls) {
        if (url.isLocalFile())
            paths << url.toLocalFile();
    }
    if (paths.isEmpty() || !portalAvailable())
        return;
    m_state = std::make_shared<State>();
    std::shared_ptr<State> state = m_state;
    QtConcurrent::run(registrationPool(), [state, paths]() {
        const QString key = registerFiles(paths);
        QMutexLocker lock(&state->mutex);
        state->key = key;
        state->done = true;
        state->ready.wakeAll();
    });
#endif
}

PaneroPortalMimeData::~PaneroPortalMimeData()
{
#ifndef Q_OS_WIN
    if (!m_state || !QCoreApplication::instance())
        return;
    // the drop (or paste) is over; the receiver may still be reading the files
    std::shared_ptr<State> state = m_state;
    QTimer::singleShot(KeepTransferMs, QCoreApplication::instance(), [state]() {
        QMutexLocker lock(&state->mutex);
        if (state->key.isEmpty())
            return;
        QDBusMessage stop = QDBusMessage::createMethodCall(Service, Path, Interface, QStringLiteral("StopTransfer"));
        stop << state->key;
        QDBusConnection::sessionBus().call(stop, QDBus::NoBlock);
    });
#endif
}

QStringList PaneroPortalMimeData::formats() const
{
    QStringList list = QMimeData::formats();
    if (m_state)
        list << QString::fromLatin1(PaneroPortalDrag::MimeType);
    return list;
}

bool PaneroPortalMimeData::hasFormat(const QString &mimeType) const
{
    return (m_state && mimeType == QLatin1String(PaneroPortalDrag::MimeType)) || QMimeData::hasFormat(mimeType);
}

QString PaneroPortalMimeData::portalKey(int timeoutMs) const
{
    if (!m_state)
        return QString();
    QMutexLocker lock(&m_state->mutex);
    if (!m_state->done)
        m_state->ready.wait(&m_state->mutex, timeoutMs);
    return m_state->key;
}

QVariant PaneroPortalMimeData::retrieveData(const QString &mimeType, QVariant::Type type) const
{
    if (m_state && mimeType == QLatin1String(PaneroPortalDrag::MimeType))
        return portalKey().toUtf8();
    return QMimeData::retrieveData(mimeType, type);
}

QMimeData *PaneroPortalDrag::createMimeData(const QList<QUrl> &urls)
{
    return new PaneroPortalMimeData(urls);
}

QMimeData *PaneroPortalDrag::wrap(QMimeData *base)
{
    auto *data = new PaneroPortalMimeData(base->urls());
    for (const QString &format : base->formats())
        data->setData(format, base->data(format));
    delete base;
    return data;
}

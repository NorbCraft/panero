/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroinstance.h"

#ifdef Q_OS_WIN
#include "windows/paneropipe.h"
#endif

#include <QCoreApplication>
#ifndef Q_OS_WIN
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#endif
#include <QDebug>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QSemaphore>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <atomic>
#include <memory>

namespace
{
#ifdef Q_OS_WIN
const QString PipeName = QStringLiteral("window");
PaneroPipe *pipe = nullptr;
#else
const QString ConnectionName = QStringLiteral("panero-window");
const QString ObjectPath = QStringLiteral("/Window");
QThread *worker = nullptr;
#endif
constexpr int TakeMs = 3000; ///< a window that is busy for longer does not get the start
constexpr int CallMs = 5000;
constexpr int PlaceMs = 500; ///< answered without the main thread
constexpr int SameStartMs = 1000; ///< after the window has shown
constexpr int Edge = 40; ///< of the window behind: its title bar is seen

QString configPlace()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
}

void trace(const char *what)
{
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: instance %s\n", what);
}
}

QVariantMap PaneroInstance::Launch::toMap() const
{
    return {{QStringLiteral("items"), items},
            {QStringLiteral("left"), left},
            {QStringLiteral("right"), right},
            {QStringLiteral("fromTool"), fromTool},
            {QStringLiteral("marks"), marks},
            {QStringLiteral("token"), token},
            {QStringLiteral("background"), background},
            {QStringLiteral("config"), configPlace()}};
}

PaneroInstance::Launch PaneroInstance::Launch::fromMap(const QVariantMap &map)
{
    Launch launch;
    launch.items = map.value(QStringLiteral("items")).toStringList();
    launch.left = map.value(QStringLiteral("left")).toStringList();
    launch.right = map.value(QStringLiteral("right")).toStringList();
    launch.fromTool = map.value(QStringLiteral("fromTool")).toBool();
    launch.marks = map.value(QStringLiteral("marks")).toStringList();
    launch.token = map.value(QStringLiteral("token")).toString();
    launch.background = map.value(QStringLiteral("background")).toBool();
    return launch;
}

QString PaneroInstance::busName()
{
    return QStringLiteral(PANERO_APP_ID ".Window");
}

PaneroInstance *PaneroInstance::self()
{
    static PaneroInstance *instance = new PaneroInstance; // the thread may use it until the very end
    return instance;
}

#ifdef Q_OS_WIN
bool PaneroInstance::request(bool queue)
{
    if (!pipe) {
        PaneroInstance *instance = self();
        pipe = new PaneroPipe(PipeName, [instance](const QString &method, const QVariantList &arguments, const PaneroPipe::Reply &reply) {
            if (method == QLatin1String("open"))
                reply(instance->open(arguments.value(0).toMap()));
            else if (method == QLatin1String("placeForAnother"))
                reply(instance->placeForAnother());
        });
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, []() { leave(); });
    }
    const bool owner = queue ? pipe->join() : pipe->claim();
    trace(owner ? "owner" : queue ? "queued" : "another");
    return owner;
}
#else
bool PaneroInstance::request(bool queue)
{
    // a connection of its own: calls on Qt's session bus wait for the main thread's event loop
    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, ConnectionName);
    if (!bus.isConnected() || !bus.interface())
        return false;
    PaneroInstance *instance = self();
    if (!worker) {
        worker = new QThread(qApp);
        worker->setObjectName(QStringLiteral("panero-window"));
        instance->moveToThread(worker);
        worker->start();
        // the object first: whoever finds the name finds it too
        if (!bus.registerObject(ObjectPath, instance, QDBusConnection::ExportScriptableSlots))
            qWarning() << "Could not register" << ObjectPath << bus.lastError();
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, []() { leave(); });
    }
    const QDBusReply<QDBusConnectionInterface::RegisterServiceReply> reply =
        bus.interface()->registerService(busName(), queue ? QDBusConnectionInterface::QueueService : QDBusConnectionInterface::DontQueueService,
                                         QDBusConnectionInterface::DontAllowReplacement);
    const bool owner = reply.isValid() && reply.value() == QDBusConnectionInterface::ServiceRegistered;
    trace(owner ? "owner" : queue ? "queued" : "another");
    return owner;
}
#endif

bool PaneroInstance::claim()
{
    return request(false);
}

void PaneroInstance::join()
{
    self()->m_first = request(true);
}

void PaneroInstance::setWindowRect(const QRect &rect)
{
    PaneroInstance *instance = self();
    QMutexLocker lock(&instance->m_mutex);
    instance->m_window = rect;
}

void PaneroInstance::setSeen(bool seen)
{
    PaneroInstance *instance = self();
    QMutexLocker lock(&instance->m_mutex);
    if (seen && !instance->m_seen)
        instance->m_seenSince.start();
    instance->m_seen = seen;
}

QRect PaneroInstance::besideOther()
{
    if (self()->m_first)
        return {};
#ifdef Q_OS_WIN
    return PaneroPipe::call(PipeName, QStringLiteral("placeForAnother"), {}, PlaceMs).toRect();
#else
    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, ConnectionName);
    const QDBusReply<QRect> reply =
        bus.call(QDBusMessage::createMethodCall(busName(), ObjectPath, busName(), QStringLiteral("placeForAnother")), QDBus::Block, PlaceMs);
    return reply.isValid() ? reply.value() : QRect();
#endif
}

QRect PaneroInstance::besideWindow(const QRect &window, int nth)
{
    const QSize least(760, 480); // (a small window: the two are at least not the same)
    const int edge = ((nth - 1) % 3 + 1) * Edge;
    QRect rect = window.adjusted(edge, edge, -edge, -edge);
    rect.setSize(rect.size().expandedTo(least.boundedTo(window.size())));
    return rect;
}

bool PaneroInstance::handOver(const Launch &launch)
{
#ifdef Q_OS_WIN
    const bool taken = PaneroPipe::call(PipeName, QStringLiteral("open"), {launch.toMap()}, CallMs).toBool();
#else
    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, ConnectionName);
    QDBusMessage call = QDBusMessage::createMethodCall(busName(), ObjectPath, busName(), QStringLiteral("open"));
    call << launch.toMap();
    const QDBusMessage reply = bus.call(call, QDBus::Block, CallMs);
    const bool taken = reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty() && reply.arguments().constFirst().toBool();
#endif
    trace(taken ? "handed over" : "not taken");
    return taken;
}

void PaneroInstance::handOver(const Launch &launch, QObject *context, const std::function<void(bool)> &done)
{
    auto *watcher = new QFutureWatcher<bool>(context);
    QObject::connect(watcher, &QFutureWatcher<bool>::finished, context, [watcher, done]() {
        watcher->deleteLater();
        done(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([launch]() { return handOver(launch); }));
}

void PaneroInstance::ready(const Handler &handler)
{
    PaneroInstance *instance = self();
    QList<Launch> waiting;
    {
        QMutexLocker lock(&instance->m_mutex);
        instance->m_handler = handler;
        waiting.swap(instance->m_waiting);
    }
    if (!waiting.isEmpty()) {
        QTimer::singleShot(0, qApp, [waiting, handler]() {
            for (const Launch &launch : waiting)
                handler(launch);
        });
    }
}

void PaneroInstance::leave()
{
    PaneroInstance *instance = self();
    {
        QMutexLocker lock(&instance->m_mutex);
        if (instance->m_leaving)
            return;
        instance->m_leaving = true;
    }
#ifdef Q_OS_WIN
    if (pipe)
        pipe->leave();
#else
    if (worker) {
        QDBusConnection bus(ConnectionName);
        if (bus.interface())
            bus.interface()->unregisterService(busName());
        worker->quit();
        worker->wait();
    }
#endif
}

// In the thread of its own.
QRect PaneroInstance::placeForAnother()
{
    QMutexLocker lock(&m_mutex);
    return m_leaving || !m_window.isValid() ? QRect() : besideWindow(m_window, ++m_others);
}

// In the thread of its own.
bool PaneroInstance::open(const QVariantMap &map)
{
    // another home folder (a development build, a test): another Panero
    if (map.value(QStringLiteral("config")).toString() != configPlace())
        return false;
    const Launch launch = Launch::fromMap(map);
    Handler handler;
    {
        QMutexLocker lock(&m_mutex);
        if (m_leaving)
            return false;
        if (!m_handler) { // the window is being built
            m_waiting << launch;
            return true;
        }
        // another window is wanted, unless a double click on the icon started Panero twice
        if (launch.isPlain() && m_seen && m_seenSince.elapsed() > SameStartMs)
            return false;
        handler = m_handler;
    }
    enum State { Waiting, Taken, Withdrawn };
    struct Request {
        std::atomic<int> state{Waiting};
        QSemaphore taken;
    };
    auto request = std::make_shared<Request>();
    QMetaObject::invokeMethod(qApp, [request, handler, launch]() {
        int expected = Waiting;
        if (!request->state.compare_exchange_strong(expected, Taken))
            return; // too late: the new process shows it
        request->taken.release();
        handler(launch);
    }, Qt::QueuedConnection);
    QElapsedTimer since;
    since.start();
    while (since.elapsed() < TakeMs) {
        if (request->taken.tryAcquire(1, 100))
            return true;
        QMutexLocker lock(&m_mutex);
        if (m_leaving) // the main thread waits for this one to end
            break;
    }
    int expected = Waiting;
    return !request->state.compare_exchange_strong(expected, Withdrawn);
}

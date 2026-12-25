/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerorunningtools.h"

#include "paneroimageviewerservice.h"
#include "Tools/panerotools.h"

#include <QCoreApplication>

#ifdef Q_OS_WIN
#include "windows/paneropipe.h"
#include <QPointer>
#else
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDebug>
#endif

namespace
{
/// How long a new Panero waits for a sign of life
constexpr int HandOverWait = 3000;

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

#ifdef Q_OS_WIN
const QString PipeName = QStringLiteral("tools");
constexpr int OpenWait = 25000; ///< it answers: a window may take its time
QPointer<PaneroImageViewerService> photosService;

PaneroPipe *pipe()
{
    static PaneroPipe *const one = [] {
        auto *made = new PaneroPipe(PipeName, [](const QString &method, const QVariantList &arguments, const PaneroPipe::Reply &reply) {
            // on the main thread: a sign of life is one of the window
            QMetaObject::invokeMethod(qApp, [method, arguments, reply]() {
                if (!photosService)
                    return; // not ready yet: whoever asks opens the files itself
                if (method == QLatin1String("alive"))
                    reply(true);
                else if (method == QLatin1String("photos"))
                    reply(photosService->openImages(arguments.value(0).toStringList()));
                else if (method == QLatin1String("open"))
                    reply(PaneroTools::self()->open(arguments.value(0).toString(), arguments.value(1).toStringList(), arguments.value(2).toString(), QString()));
            }, Qt::QueuedConnection);
        });
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [made]() { made->leave(); });
        return made;
    }();
    return one;
}

bool ask(const QString &method, const QVariantList &arguments, bool *answered)
{
    bool said = false;
    PaneroPipe::call(PipeName, QStringLiteral("alive"), {}, HandOverWait, &said);
    bool result = false;
    if (said)
        result = PaneroPipe::call(PipeName, method, arguments, OpenWait, &said).toBool();
    if (!said && tracing())
        fprintf(stderr, "ui: hand-over %s no answer\n", qPrintable(method));
    if (answered)
        *answered = said;
    return said && result;
}
#else
const QString Service = QStringLiteral(PANERO_APP_ID);
const QString PhotosObject = QStringLiteral("/ImageViewer");
const QString ToolsObject = QStringLiteral("/Tools");

/// A call to the running Panero that waits at most HandOverWait for a sign of life.
/// QDBusInterface first asks the object for its interface and then waits D-Bus's 25 s for
/// every answer, so a busy window kept the new process waiting for up to a minute. The running
/// Panero is asked first with @p probe, which answers at once; only then comes @p method, which
/// may take as long as it needs (it may open a window). An older Panero without @p probe
/// answers "unknown method": then @p method gets HandOverWait too.
bool ask(const QString &object, const QString &interface, const QString &probe, const QString &method, const QVariantList &arguments, bool *answered)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (answered)
        *answered = false;
    const QDBusMessage alive = bus.call(QDBusMessage::createMethodCall(Service, object, interface, probe), QDBus::Block, HandOverWait);
    int timeout = -1; // D-Bus's own: the running Panero answers
    if (alive.type() != QDBusMessage::ReplyMessage) {
        const QString error = alive.errorName();
        if (error != QLatin1String("org.freedesktop.DBus.Error.UnknownMethod")
            && error != QLatin1String("org.freedesktop.DBus.Error.UnknownInterface")) {
            if (tracing())
                fprintf(stderr, "ui: hand-over %s no answer (%s)\n", qPrintable(method), qPrintable(error));
            return false;
        }
        timeout = HandOverWait;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(Service, object, interface, method);
    call.setArguments(arguments);
    const QDBusMessage reply = bus.call(call, QDBus::Block, timeout);
    const bool said = reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty();
    if (answered)
        *answered = said;
    return said && reply.arguments().constFirst().toBool();
}
#endif
}

#ifdef Q_OS_WIN
bool PaneroRunningTools::claim()
{
    return pipe()->claim();
}

void PaneroRunningTools::join()
{
    pipe()->join();
}

void PaneroRunningTools::offer(PaneroImageViewerService *photos)
{
    photosService = photos;
}

bool PaneroRunningTools::open(const QString &tool, const QStringList &files, const QString &position, const QString &, bool *answered)
{
    return ask(QStringLiteral("open"), {tool, files, position}, answered);
}

bool PaneroRunningTools::openPhotos(const QStringList &files, const QString &)
{
    return ask(QStringLiteral("photos"), {files}, nullptr);
}
#else
bool PaneroRunningTools::claim()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    return bus.isConnected() && bus.registerService(Service);
}

void PaneroRunningTools::join()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected())
        bus.interface()->registerService(Service, QDBusConnectionInterface::QueueService, QDBusConnectionInterface::DontAllowReplacement);
}

void PaneroRunningTools::offer(PaneroImageViewerService *photos)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    if (!bus.registerObject(PhotosObject, photos, QDBusConnection::ExportScriptableSlots))
        qWarning() << "Could not register the Panero image viewer" << bus.lastError();
    if (!bus.registerObject(ToolsObject, PaneroTools::self(), QDBusConnection::ExportScriptableSlots))
        qWarning() << "Could not register Panero's tools" << bus.lastError();
}

bool PaneroRunningTools::open(const QString &tool, const QStringList &files, const QString &position, const QString &token, bool *answered)
{
    return ask(ToolsObject, QStringLiteral(PANERO_APP_ID ".Tools"), QStringLiteral("available"), QStringLiteral("open"), {tool, files, position, token}, answered);
}

bool PaneroRunningTools::openPhotos(const QStringList &files, const QString &token)
{
    return ask(PhotosObject, QStringLiteral(PANERO_APP_ID ".ImageViewer"), QStringLiteral("isRunning"), QStringLiteral("openImagesActivated"), {files, token}, nullptr);
}
#endif

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroportalservice.h"

#include "paneroportalconfig.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusPendingCallWatcher>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QTimer>

#include <limits>

namespace
{
const QByteArray LinePrefix = QByteArrayLiteral("PANERO-CHOOSER ");

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

void trace(const QString &text)
{
    if (tracing())
        qInfo("ui: portal %s", qPrintable(text));
}

/// The fallback is not there (not installed, not running, not this interface): the next one is tried.
bool isMissing(const QString &errorName)
{
    return errorName == QLatin1String("org.freedesktop.DBus.Error.ServiceUnknown") || errorName == QLatin1String("org.freedesktop.DBus.Error.NameHasNoOwner")
        || errorName == QLatin1String("org.freedesktop.DBus.Error.UnknownMethod") || errorName == QLatin1String("org.freedesktop.DBus.Error.UnknownObject")
        || errorName == QLatin1String("org.freedesktop.DBus.Error.UnknownInterface")
        || errorName.startsWith(QLatin1String("org.freedesktop.DBus.Error.Spawn"));
}
} // namespace

// ================================================================ the interface

PaneroPortalFileChooser::PaneroPortalFileChooser(QObject *parent)
    : QObject(parent)
{
}

int PaneroPortalFileChooser::openRequests() const
{
    return m_open;
}

uint PaneroPortalFileChooser::OpenFile(const QDBusObjectPath &, const QString &, const QString &, const QString &, const QVariantMap &, QVariantMap &)
{
    start(PaneroPortal::Method::OpenFile);
    return 2;
}

uint PaneroPortalFileChooser::SaveFile(const QDBusObjectPath &, const QString &, const QString &, const QString &, const QVariantMap &, QVariantMap &)
{
    start(PaneroPortal::Method::SaveFile);
    return 2;
}

uint PaneroPortalFileChooser::SaveFiles(const QDBusObjectPath &, const QString &, const QString &, const QString &, const QVariantMap &, QVariantMap &)
{
    start(PaneroPortal::Method::SaveFiles);
    return 2;
}

void PaneroPortalFileChooser::start(PaneroPortal::Method method)
{
    // the answer comes when the chooser (or the fallback) has one
    setDelayedReply(true);
    auto *job = new PaneroPortalJob(method, message(), this);
    ++m_open;
    connect(job, &PaneroPortalJob::finished, this, [this, job]() {
        --m_open;
        job->deleteLater();
        Q_EMIT requestsChanged();
    });
    Q_EMIT requestsChanged();
    job->start();
}

// ================================================================ one request

PaneroPortalJob::PaneroPortalJob(PaneroPortal::Method method, const QDBusMessage &message, QObject *parent)
    : QObject(parent)
    , m_method(method)
    , m_message(message)
{
    static int counter = 0;
    m_id = ++counter;
    const QList<QVariant> arguments = message.arguments();
    m_handle = arguments.value(0).value<QDBusObjectPath>();
    m_options = qdbus_cast<QVariantMap>(arguments.value(4));
}

PaneroPortalJob::~PaneroPortalJob()
{
    if (m_chooser) {
        m_chooser->disconnect(this);
        if (m_chooser->state() != QProcess::NotRunning) {
            m_chooser->kill();
            m_chooser->waitForFinished(1000);
        }
    }
    if (!m_handle.path().isEmpty())
        QDBusConnection::sessionBus().unregisterObject(m_handle.path());
}

int PaneroPortalJob::showTimeout()
{
    return 5;
}

QString PaneroPortalJob::chooserProgram() const
{
    if (qEnvironmentVariableIsSet("PANERO_PORTAL_CHOOSER"))
        return qEnvironmentVariable("PANERO_PORTAL_CHOOSER"); // the window tests' faults
    // panero-portal is in …/libexec/panero, the program in …/bin (also in a test stage)
    return QDir::cleanPath(QCoreApplication::applicationDirPath() + QLatin1Char('/') + QLatin1String(PANERO_PORTAL_BIN_RELATIVE) + QLatin1String("/panero"));
}

void PaneroPortalJob::start()
{
    const QList<QVariant> arguments = m_message.arguments();
    trace(QStringLiteral("request %1 method=%2 app=%3 title=%4")
              .arg(m_id)
              .arg(PaneroPortal::methodName(m_method), arguments.value(1).toString(), arguments.value(3).toString()));
    if (!m_handle.path().isEmpty()) {
        m_request = new PaneroPortalRequestObject(this);
        connect(m_request, &PaneroPortalRequestObject::closeRequested, this, &PaneroPortalJob::close);
        if (!QDBusConnection::sessionBus().registerObject(m_handle.path(), m_request, QDBusConnection::ExportAllSlots))
            trace(QStringLiteral("request %1 handle not registered %2").arg(m_id).arg(m_handle.path()));
    }

    const QString program = chooserProgram();
    const QFileInfo info(program);
    if (program.isEmpty() || !info.isFile() || !info.isExecutable()) {
        fallback(QStringLiteral("missing"));
        return;
    }
    QJsonObject request = PaneroPortal::chooserRequest(m_method, arguments.value(2).toString(), arguments.value(3).toString(), m_options);
    // the chooser ends when this process is gone (nobody would get its answer)
    request.insert(QStringLiteral("owner"), static_cast<int>(QCoreApplication::applicationPid()));
    m_chooser = new QProcess(this);
    m_chooser->setProgram(program);
    m_chooser->setArguments({QStringLiteral("--portal-chooser")});
    // An X11 program in a Wayland session (Electron, older programs): only an X11 window
    // can stay above its window
    if (request.value(QStringLiteral("parent")).toString().startsWith(QLatin1String("x11:")) && qEnvironmentVariableIsSet("DISPLAY")
        && !qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("xcb"));
        m_chooser->setProcessEnvironment(environment);
    }
    m_chooser->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_chooser, &QProcess::readyReadStandardOutput, this, &PaneroPortalJob::readChooser);
    connect(m_chooser, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, &PaneroPortalJob::chooserEnded);
    connect(m_chooser, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            chooserEnded();
    });
    m_showTimer = new QTimer(this);
    m_showTimer->setSingleShot(true);
    m_showTimer->setTimerType(Qt::PreciseTimer); // 5 s, not 4.75 (a coarse timer may fire 5 % early)
    m_showTimer->setInterval(showTimeout() * 1000);
    connect(m_showTimer, &QTimer::timeout, this, [this]() {
        if (!m_shown && !m_replied)
            fallback(QStringLiteral("timeout"));
    });
    m_chooser->start();
    m_chooser->write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    m_chooser->closeWriteChannel();
    m_showTimer->start();
    trace(QStringLiteral("chooser %1 pid=%2").arg(m_id).arg(m_chooser->processId()));
}

void PaneroPortalJob::readChooser()
{
    if (!m_chooser)
        return;
    m_output += m_chooser->readAllStandardOutput();
    int end;
    while ((end = m_output.indexOf('\n')) >= 0) {
        const QByteArray line = m_output.left(end).trimmed();
        m_output.remove(0, end + 1);
        if (!line.startsWith(LinePrefix))
            continue; // anything else the program prints
        const QByteArray text = line.mid(LinePrefix.size());
        if (text == "shown") {
            m_shown = true;
            m_showTimer->stop();
            trace(QStringLiteral("shown %1").arg(m_id));
        } else if (text.startsWith("result ")) {
            const QJsonObject answer = QJsonDocument::fromJson(text.mid(7)).object();
            const uint response = answer.value(QStringLiteral("response")).toInt(2) == 0 ? 0 : 1;
            reply(response, PaneroPortal::portalResults(m_method, m_options, answer));
        }
    }
}

void PaneroPortalJob::chooserEnded()
{
    if (m_replied) {
        Q_EMIT finished();
        return;
    }
    if (m_closed) {
        reply(2, QVariantMap());
        return;
    }
    if (!m_fallback.isEmpty() || !m_chooser)
        return; // already handed over
    const bool crashed = m_chooser->exitStatus() == QProcess::CrashExit || m_chooser->error() == QProcess::FailedToStart;
    fallback(crashed ? QStringLiteral("crash") : QStringLiteral("exit %1").arg(m_chooser->exitCode()));
}

void PaneroPortalJob::fallback(const QString &reason)
{
    if (m_replied || !m_fallback.isEmpty())
        return;
    if (m_showTimer)
        m_showTimer->stop();
    if (m_chooser) {
        m_chooser->disconnect(this);
        if (m_chooser->state() != QProcess::NotRunning) {
            m_chooser->kill();
            m_chooser->waitForFinished(1000);
        }
    }
    if (m_closed) {
        reply(2, QVariantMap());
        return;
    }
    m_fallbacks = PaneroPortalConfig::fallbackBackends();
    trace(QStringLiteral("fallback %1 reason=%2 to=%3").arg(m_id).arg(reason, m_fallbacks.join(QLatin1Char(','))));
    tryNextFallback();
}

void PaneroPortalJob::tryNextFallback()
{
    if (m_fallbacks.isEmpty()) {
        trace(QStringLiteral("no fallback %1").arg(m_id));
        m_fallback = QStringLiteral("none");
        reply(2, QVariantMap());
        return;
    }
    m_fallback = m_fallbacks.takeFirst();
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.impl.portal.desktop.") + m_fallback,
                                                       QStringLiteral("/org/freedesktop/portal/desktop"),
                                                       QStringLiteral("org.freedesktop.impl.portal.FileChooser"),
                                                       PaneroPortal::methodName(m_method));
    call.setArguments(m_message.arguments());
    // the dialog stays open as long as the user needs: no time limit
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, std::numeric_limits<int>::max()), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher]() {
        watcher->deleteLater();
        const QDBusMessage answer = watcher->reply();
        if (answer.type() == QDBusMessage::ErrorMessage) {
            trace(QStringLiteral("fallback %1 %2 failed: %3").arg(m_id).arg(m_fallback, answer.errorName()));
            if (isMissing(answer.errorName()) && !m_closed) {
                tryNextFallback();
                return;
            }
            reply(2, QVariantMap());
            return;
        }
        if (m_replied)
            return;
        m_replied = true;
        QDBusConnection::sessionBus().send(m_message.createReply(answer.arguments()));
        trace(QStringLiteral("answered %1 by=%2 response=%3").arg(m_id).arg(m_fallback).arg(answer.arguments().value(0).toUInt()));
        Q_EMIT finished();
    });
}

void PaneroPortalJob::reply(uint response, const QVariantMap &results)
{
    if (m_replied)
        return;
    m_replied = true;
    if (m_showTimer)
        m_showTimer->stop();
    QDBusConnection::sessionBus().send(m_message.createReply(QVariantList{QVariant::fromValue(response), QVariant::fromValue(results)}));
    trace(QStringLiteral("answered %1 by=panero response=%2 uris=%3")
              .arg(m_id)
              .arg(response)
              .arg(results.value(QStringLiteral("uris")).toStringList().join(QLatin1Char('|'))));
    if (m_chooser && m_chooser->state() != QProcess::NotRunning) {
        // the chooser ends by itself after its answer; not later than in 3 s
        QTimer::singleShot(3000, this, [this]() {
            if (m_chooser && m_chooser->state() != QProcess::NotRunning)
                m_chooser->kill();
        });
        return;
    }
    QTimer::singleShot(0, this, &PaneroPortalJob::finished);
}

void PaneroPortalJob::close()
{
    if (m_closed || m_replied)
        return;
    m_closed = true;
    trace(QStringLiteral("closed %1").arg(m_id));
    if (!m_fallback.isEmpty() && m_fallback != QLatin1String("none")) {
        // the fallback's dialog closes; its answer is passed on
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.impl.portal.desktop.") + m_fallback, m_handle.path(),
                                                           QStringLiteral("org.freedesktop.impl.portal.Request"), QStringLiteral("Close"));
        QDBusConnection::sessionBus().asyncCall(call);
        return;
    }
    if (m_chooser && m_chooser->state() != QProcess::NotRunning) {
        m_chooser->kill();
        return; // chooserEnded() answers
    }
    reply(2, QVariantMap());
}

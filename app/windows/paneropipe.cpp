/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropipe.h"

#include <QCryptographicHash>
#include <QDataStream>
#include <QDebug>
#include <QElapsedTimer>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include <windows.h>

namespace
{
constexpr int StartMs = 500; ///< between taking the name and answering
constexpr int AgainMs = 300; ///< in line, and nobody answers yet

/// The user a process belongs to; empty when Windows does not say.
QByteArray userOf(HANDLE process)
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token))
        return {};
    alignas(TOKEN_USER) char buffer[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
    DWORD size = 0;
    QByteArray user;
    if (GetTokenInformation(token, TokenUser, buffer, sizeof buffer, &size)) {
        const PSID sid = reinterpret_cast<TOKEN_USER *>(buffer)->User.Sid;
        user = QByteArray(static_cast<const char *>(sid), int(GetLengthSid(sid)));
    }
    CloseHandle(token);
    return user;
}

bool isElevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    const bool elevated = GetTokenInformation(token, TokenElevation, &elevation, sizeof elevation, &size) && elevation.TokenIsElevated;
    CloseHandle(token);
    return elevated;
}

QString fullName(const QString &name)
{
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(userOf(GetCurrentProcess()));
    hash.addData(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation).toLower().toUtf8());
    hash.addData(isElevated() ? "administrator" : "user");
    return QStringLiteral("panero-%1-%2-%3").arg(name).arg(session).arg(QString::fromLatin1(hash.result().toHex().left(32)));
}

/// The process at the other end of @p socket is the user's own; it may bring a window to the front.
bool trusts(const QLocalSocket &socket)
{
    ULONG id = 0;
    if (!GetNamedPipeServerProcessId(reinterpret_cast<HANDLE>(socket.socketDescriptor()), &id))
        return false;
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!process)
        return false;
    const QByteArray user = userOf(process);
    CloseHandle(process);
    if (user.isEmpty() || user != userOf(GetCurrentProcess()))
        return false;
    AllowSetForegroundWindow(id);
    return true;
}
}

/// The pipe's part that lives in its thread.
class PaneroPipeEnd : public QObject
{
public:
    PaneroPipeEnd(const QString &name, const PaneroPipe::Handler &handler)
        : m_name(fullName(name))
        , m_handler(handler)
    {
        m_thread.setObjectName(QStringLiteral("panero-") + name);
        moveToThread(&m_thread);
        m_thread.start();
    }

    /// Runs @p work in the pipe's thread and waits for it.
    void run(const std::function<void()> &work)
    {
        if (m_thread.isRunning())
            QMetaObject::invokeMethod(this, work, Qt::BlockingQueuedConnection);
    }

    void stop()
    {
        run([this]() { giveBack(); });
        m_thread.quit();
        m_thread.wait();
    }

    bool take()
    {
        if (m_server)
            return true;
        if (!m_mutex)
            m_mutex = CreateMutexW(nullptr, FALSE, reinterpret_cast<const wchar_t *>(QString(QStringLiteral("Local\\") + m_name).utf16()));
        const DWORD state = m_mutex ? WaitForSingleObject(m_mutex, 0) : DWORD(WAIT_FAILED);
        if (state != WAIT_OBJECT_0 && state != WAIT_ABANDONED)
            return false;
        m_server = new QLocalServer(this);
        m_server->setSocketOptions(QLocalServer::UserAccessOption);
        connect(m_server, &QLocalServer::newConnection, this, [this]() {
            while (QLocalSocket *socket = m_server->nextPendingConnection()) {
                connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QLocalSocket::readyRead, this, [this, socket]() { read(socket); });
                read(socket);
            }
        });
        if (!m_server->listen(m_name))
            qWarning() << "Panero: the pipe" << m_name << "cannot answer:" << m_server->errorString();
        return true;
    }

    void waitInLine()
    {
        if (m_left || m_line || take())
            return;
        m_line = new QLocalSocket(this);
        m_line->connectToServer(m_name);
        const bool connected = m_line->waitForConnected(StartMs);
        const auto next = [this]() {
            if (!m_line)
                return;
            m_line->deleteLater();
            m_line = nullptr;
            waitInLine();
        };
        if (connected)
            connect(m_line, &QLocalSocket::disconnected, this, next, Qt::QueuedConnection);
        else
            QTimer::singleShot(AgainMs, this, next);
    }

private:
    void read(QLocalSocket *socket)
    {
        QDataStream in(socket);
        in.setVersion(QDataStream::Qt_5_15);
        in.startTransaction();
        QString method;
        QVariantList arguments;
        in >> method >> arguments;
        if (!in.commitTransaction())
            return;
        const QPointer<QLocalSocket> to(socket);
        m_handler(method, arguments, [this, to](const QVariant &value) {
            QMetaObject::invokeMethod(this, [to, value]() {
                if (!to)
                    return;
                QByteArray data;
                QDataStream out(&data, QIODevice::WriteOnly);
                out.setVersion(QDataStream::Qt_5_15);
                out << value;
                to->write(data);
                to->flush();
            }, Qt::QueuedConnection);
        });
    }

    void giveBack()
    {
        m_left = true;
        // the name first: the next in line comes as soon as its connection breaks
        if (m_server)
            ReleaseMutex(m_mutex);
        delete m_line;
        m_line = nullptr;
        delete m_server; // with its connections
        m_server = nullptr;
        if (m_mutex)
            CloseHandle(m_mutex);
        m_mutex = nullptr;
    }

    const QString m_name;
    const PaneroPipe::Handler m_handler;
    QThread m_thread;
    HANDLE m_mutex = nullptr; ///< taken while m_server is there
    QLocalServer *m_server = nullptr;
    QLocalSocket *m_line = nullptr; ///< to the process that has the name
    bool m_left = false;
};

PaneroPipe::PaneroPipe(const QString &name, const Handler &handler)
    : m_end(new PaneroPipeEnd(name, handler)) // stays: an answer may come until the very end
{
}

bool PaneroPipe::claim()
{
    bool taken = false;
    m_end->run([this, &taken]() { taken = m_end->take(); });
    return taken;
}

bool PaneroPipe::join()
{
    bool taken = false;
    m_end->run([this, &taken]() {
        taken = m_end->take();
        if (!taken)
            m_end->waitInLine();
    });
    return taken;
}

void PaneroPipe::leave()
{
    m_end->stop();
}

QVariant PaneroPipe::call(const QString &name, const QString &method, const QVariantList &arguments, int timeout, bool *answered)
{
    if (answered)
        *answered = false;
    QElapsedTimer since;
    since.start();
    const auto left = [&since, timeout]() { return qMax(0, timeout - int(since.elapsed())); };
    const QString pipe = fullName(name);
    QLocalSocket socket;
    for (;;) {
        socket.connectToServer(pipe);
        if (socket.waitForConnected(left()))
            break;
        if (since.elapsed() >= qMin(timeout, StartMs))
            return {};
        QThread::msleep(20);
    }
    if (!trusts(socket))
        return {};
    QByteArray data;
    QDataStream out(&data, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_5_15);
    out << method << arguments;
    socket.write(data);
    socket.flush();
    QDataStream in(&socket);
    in.setVersion(QDataStream::Qt_5_15);
    for (;;) {
        in.startTransaction();
        QVariant value;
        in >> value;
        if (in.commitTransaction()) {
            if (answered)
                *answered = true;
            return value;
        }
        if (left() == 0 || !socket.waitForReadyRead(left()))
            return {};
    }
}

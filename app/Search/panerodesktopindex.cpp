/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerodesktopindex.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QDir>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QtEndian>

#ifndef Q_OS_WIN
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#endif

namespace PaneroDesktopIndex
{
namespace
{
const QString EndpointPath = QStringLiteral("/org/freedesktop/Tracker3/Endpoint");
const QString EndpointInterface = QStringLiteral("org.freedesktop.Tracker3.Endpoint");
constexpr int TimeoutMs = 8000;

bool isBelow(const QString &path, const QString &folder)
{
    return path == folder || path.startsWith(folder.endsWith(QLatin1Char('/')) ? folder : folder + QLatin1Char('/'));
}

/// The folders LocalSearch indexes with their subfolders by default (its
/// settings are GSettings, which Panero does not read: the index is asked
/// whether it knows a folder before it is used).
QStringList indexedByDefault()
{
    const QString home = QDir::homePath();
    QStringList folders;
    for (QStandardPaths::StandardLocation location : {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation, QStandardPaths::DownloadLocation,
                                                      QStandardPaths::MusicLocation, QStandardPaths::PicturesLocation, QStandardPaths::MoviesLocation}) {
        const QString folder = QDir::cleanPath(QStandardPaths::writableLocation(location));
        if (!folder.isEmpty() && folder != home && !folders.contains(folder))
            folders << folder;
    }
    return folders;
}

/// Runs @p sparql on the index; its rows (@p columns values each).
QList<QStringList> query(const QString &sparql, const QVariantMap &arguments, int columns, bool *ok)
{
    *ok = false;
#ifdef Q_OS_WIN
    Q_UNUSED(sparql)
    Q_UNUSED(arguments)
    Q_UNUSED(columns)
    return {};
#else
    const QString name = service();
    if (name.isEmpty())
        return {};
    int fds[2];
    if (::pipe2(fds, O_CLOEXEC) != 0)
        return {};
    // Qt keeps the sent message (and with it a copy of the pipe's write end)
    // while the call is pending: the call is released as soon as its reply is
    // in, then the end of the data comes when the service closes its own copy
    auto *pending = new QDBusPendingCall([&]() {
        QDBusUnixFileDescriptor out(fds[1]);
        ::close(fds[1]);
        QDBusMessage message = QDBusMessage::createMethodCall(name, EndpointPath, EndpointInterface, QStringLiteral("Query"));
        message << sparql << QVariant::fromValue(out) << arguments;
        return QDBusConnection::sessionBus().asyncCall(message, TimeoutMs);
    }());
    bool failed = false;
    const auto settle = [&]() {
        if (pending && pending->isFinished()) {
            failed = pending->isError();
            delete pending;
            pending = nullptr;
        }
    };
    QByteArray data;
    QElapsedTimer timer;
    timer.start();
    char buffer[65536];
    bool ended = false;
    while (timer.elapsed() < TimeoutMs) {
        settle();
        pollfd pfd = {fds[0], POLLIN, 0};
        const int ready = ::poll(&pfd, 1, 50);
        if (ready < 0 && errno != EINTR)
            break;
        if (ready <= 0)
            continue;
        const ssize_t n = ::read(fds[0], buffer, sizeof buffer);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            ended = n == 0;
            break;
        }
        data.append(buffer, int(n));
    }
    ::close(fds[0]);
    if (pending) {
        pending->waitForFinished();
        failed = pending->isError();
        delete pending;
    }
    if (!ended || failed)
        return {};
    return parseCursor(data, columns, ok);
#endif
}

QString cleanWords(const QStringList &words)
{
    // FTS syntax characters out: the index gets plain words, all of them must match
    QStringList clean;
    for (const QString &word : words) {
        QString w = word;
        w.remove(QRegularExpression(QStringLiteral("[\"'*^():{}\\[\\]\\\\+\\-]")));
        if (!w.isEmpty())
            clean << w;
    }
    return clean.join(QLatin1Char(' '));
}
} // namespace

QString service()
{
#ifdef Q_OS_WIN
    return QString();
#else
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    if (!bus)
        return QString();
    // GNOME 47 and later name it LocalSearch; before, Tracker's miner
    static const QStringList names = {QStringLiteral("org.freedesktop.LocalSearch3"), QStringLiteral("org.freedesktop.Tracker3.Miner.Files")};
    for (const QString &name : names) {
        if (bus->isServiceRegistered(name))
            return name;
    }
    const QStringList activatable = bus->activatableServiceNames();
    for (const QString &name : names) {
        if (activatable.contains(name))
            return name;
    }
    return QString();
#endif
}

QStringList coveredFolders(const QStringList &roots)
{
    QStringList candidates;
    const QStringList indexed = indexedByDefault();
    for (const QString &rootPath : roots) {
        const QString root = QDir::cleanPath(rootPath);
        for (const QString &folder : indexed) {
            if (isBelow(root, folder)) {
                if (!candidates.contains(root))
                    candidates << root;
                break;
            }
            if (isBelow(folder, root) && !candidates.contains(folder))
                candidates << folder;
        }
    }
    QStringList covered;
    for (const QString &folder : qAsConst(candidates)) {
        bool ok = false;
        const QList<QStringList> rows = query(QStringLiteral("SELECT ?f WHERE { ?f a nfo:FileDataObject ; nie:url ~url }"),
                                              {{QStringLiteral("url"), QUrl::fromLocalFile(folder).toString(QUrl::FullyEncoded)}}, 1, &ok);
        if (ok && !rows.isEmpty())
            covered << folder;
    }
    return covered;
}

QSet<QString> documents(const QStringList &folders, const QStringList &words, bool *ok)
{
    QSet<QString> found;
    *ok = false;
    const QString match = cleanWords(words);
    if (match.isEmpty())
        return found;
    static const QString sparql = QStringLiteral(
        "SELECT DISTINCT ?url WHERE { ?ie fts:match ~match ; nie:isStoredAs ?file . ?file nie:url ?url . FILTER (STRSTARTS(?url, ~prefix)) }");
    for (const QString &folder : folders) {
        bool answered = false;
        const QString prefix = QUrl::fromLocalFile(QDir::cleanPath(folder) + QLatin1Char('/')).toString(QUrl::FullyEncoded);
        const QList<QStringList> rows = query(sparql, {{QStringLiteral("match"), match}, {QStringLiteral("prefix"), prefix}}, 1, &answered);
        if (!answered)
            return QSet<QString>();
        for (const QStringList &row : rows) {
            const QString path = QUrl(row.value(0)).toLocalFile();
            if (!path.isEmpty())
                found.insert(path);
        }
    }
    *ok = true;
    return found;
}

QList<QStringList> parseCursor(const QByteArray &data, int columns, bool *ok)
{
    // per row: int32 n, int32 types[n], int32 ends[n] (the offset of each value's
    // closing zero), then the values, each closed by a zero byte; host byte order
    QList<QStringList> rows;
    *ok = false;
    const char *p = data.constData();
    const int size = data.size();
    int at = 0;
    const auto int32 = [&](qint32 *value) {
        if (at + 4 > size)
            return false;
        *value = qFromUnaligned<qint32>(p + at);
        at += 4;
        return true;
    };
    while (at < size) {
        qint32 n = 0;
        if (!int32(&n) || n != columns)
            return {};
        at += 4 * n; // the value types
        QVector<qint32> ends(n);
        for (int i = 0; i < n; ++i) {
            if (!int32(&ends[i]))
                return {};
        }
        const int start = at;
        QStringList row;
        for (int i = 0; i < n; ++i) {
            const int from = start + (i == 0 ? 0 : ends.at(i - 1) + 1);
            const int to = start + ends.at(i);
            if (from < start || to < from || to >= size)
                return {};
            row << QString::fromUtf8(p + from, to - from);
        }
        at = start + ends.at(n - 1) + 1;
        rows << row;
    }
    *ok = true;
    return rows;
}
} // namespace PaneroDesktopIndex

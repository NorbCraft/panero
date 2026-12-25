/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroslowpaths.h"
#include "paneropaths.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QMutex>
#include <QSemaphore>
#include <QSharedPointer>
#include <QStandardPaths>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <atomic>

#include <dirent.h>
#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace
{
QStringList bases()
{
    // The image decoder can classify paths from several worker threads.
    static const QStringList b = []() {
        QStringList paths;
        // the same folders as PaneroCloudUtils::mountBaseDir()
        if (!qEnvironmentVariableIsEmpty("XDG_RUNTIME_DIR")) {
            const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
            if (!runtime.isEmpty())
                paths << runtime + QLatin1String("/panero-cloud/") << runtime + QLatin1String("/gvfs/");
        }
        paths << QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QLatin1String("/panero/mounts/");
        return paths;
    }();
    return b;
}

/// own folders below the mount bases (not gvfs: those are not Panero's)
QStringList cloudBases()
{
    static QStringList b;
    if (b.isEmpty()) {
        if (!qEnvironmentVariableIsEmpty("XDG_RUNTIME_DIR")) {
            const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
            if (!runtime.isEmpty())
                b << runtime + QLatin1String("/panero-cloud/");
        }
        b << QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QLatin1String("/panero/mounts/");
    }
    return b;
}

#ifdef Q_OS_LINUX
struct Mount {
    QByteArray point;
    bool server;
};

/// "\040" and the like in /proc/self/mountinfo
QByteArray unescaped(const QByteArray &field)
{
    if (!field.contains('\\'))
        return field;
    QByteArray out;
    for (int i = 0; i < field.size(); ++i) {
        if (field.at(i) == '\\' && i + 3 < field.size()) {
            out += char(field.mid(i + 1, 3).toInt(nullptr, 8));
            i += 3;
        } else {
            out += field.at(i);
        }
    }
    return out;
}

bool isServerType(const QByteArray &type, const QByteArray &source)
{
    static const QList<QByteArray> types{"nfs", "nfs4", "cifs", "smb3", "smbfs", "ncpfs", "afs", "coda", "ceph", "lustre", "beegfs", "gfs2",
                                         "ocfs2", "autofs", "fuse.sshfs", "fuse.davfs", "fuse.curlftpfs", "fuse.smbnetfs", "fuse.glusterfs",
                                         "fuse.rclone", "fuse.s3fs", "fuse.gcsfuse", "fuse.ceph", "fuse.kio-fuse", "fuse.google-drive-ocamlfuse"};
    // davfs2 mounts as plain "fuse", with the address as the source
    return types.contains(type) || (type == "fuse" && source.contains("://"));
}

/// the mounted file systems, read again after a second (the kernel's list: no file system is asked)
QVector<Mount> mounts()
{
    static QMutex mutex;
    static QVector<Mount> list;
    static QElapsedTimer age;
    const QMutexLocker lock(&mutex);
    if (age.isValid() && age.elapsed() < 1000)
        return list;
    list.clear();
    QFile file(QStringLiteral("/proc/self/mountinfo"));
    if (file.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> lines = file.readAll().split('\n');
        for (const QByteArray &line : lines) {
            // id parent major:minor root MOUNTPOINT options [fields] - TYPE SOURCE options
            const QList<QByteArray> f = line.split(' ');
            const int dash = f.indexOf("-", 6);
            if (dash > 0 && f.size() > dash + 2)
                list.append({unescaped(f.at(4)), isServerType(f.at(dash + 1), unescaped(f.at(dash + 2)))});
        }
    }
    age.start();
    return list;
}

/// the mount that holds @p path (of several at one place the last one is seen)
const Mount *mountOf(const QVector<Mount> &list, const QByteArray &path)
{
    const Mount *found = nullptr;
    for (const Mount &m : list) {
        if ((m.point == "/" || path == m.point || (path.startsWith(m.point) && path.at(m.point.size()) == '/'))
            && (!found || m.point.size() >= found->point.size()))
            found = &m;
    }
    return found;
}

QByteArray findServerMount(const QByteArray &absolutePath)
{
    const QVector<Mount> list = mounts();
    if (std::none_of(list.constBegin(), list.constEnd(), [](const Mount &m) { return m.server; }))
        return QByteArray();
    // one name after the other: only what is not on a server is asked whether it is a link
    QList<QByteArray> rest = absolutePath.split('/');
    QByteArray at;
    int links = 0;
    while (!rest.isEmpty()) {
        const QByteArray name = rest.takeFirst();
        if (name.isEmpty() || name == ".")
            continue;
        if (name == "..") {
            at.truncate(qMax(0, at.lastIndexOf('/')));
            continue;
        }
        const QByteArray next = at + '/' + name;
        const Mount *mount = mountOf(list, next);
        if (mount && mount->server)
            return mount->point;
        char target[PATH_MAX];
        const ssize_t length = ::readlink(next.constData(), target, sizeof target);
        if (length <= 0) {
            at = next;
            continue;
        }
        if (++links > 40)
            return QByteArray();
        const QByteArray to(target, int(length));
        if (to.startsWith('/'))
            at.clear();
        rest = to.split('/') + rest;
    }
    return QByteArray();
}
#endif

std::atomic<int> s_generation{0};

QThreadPool *prefetchPool()
{
    static QThreadPool *pool = nullptr;
    if (!pool) {
        pool = new QThreadPool;
        // a few listings at a time: faster than one by one, gentle on the provider
        pool->setMaxThreadCount(4);
        pool->setExpiryTimeout(30000);
    }
    return pool;
}

PaneroSlowPaths::Revalidator &revalidator()
{
    static PaneroSlowPaths::Revalidator r;
    return r;
}

PaneroSlowPaths::NameProvider &nameProvider()
{
    static PaneroSlowPaths::NameProvider n;
    return n;
}
} // namespace

namespace PaneroSlowPaths
{
bool isSlowPath(const QString &path)
{
    for (const QString &b : bases()) {
        if (path.startsWith(b))
            return true;
    }
    return false;
}

QString serverMount(const QString &path)
{
#ifdef Q_OS_LINUX
    if (path.startsWith(QLatin1Char('/')))
        return QFile::decodeName(findServerMount(QFile::encodeName(path)));
#elif defined(Q_OS_WIN)
    const QString place = QDir::fromNativeSeparators(path);
    if (place.startsWith(QLatin1String("//"))) {
        const int share = place.indexOf(QLatin1Char('/'), 2) + 1;
        if (share < 4 || share == place.size() || place.at(2) == QLatin1Char('?') || place.at(2) == QLatin1Char('.'))
            return QString(); // a computer alone, a device
        const int end = place.indexOf(QLatin1Char('/'), share);
        return end < 0 ? place : place.left(end);
    }
    if (place.size() > 1 && place.at(1) == QLatin1Char(':')) {
        const wchar_t root[] = {wchar_t(place.at(0).unicode()), L':', L'\\', 0};
        if (GetDriveTypeW(root) == DRIVE_REMOTE) // (Windows knows it without the server)
            return place.at(0).toUpper() + QLatin1String(":/");
    }
#else
    Q_UNUSED(path)
#endif
    return QString();
}

#ifdef Q_OS_WIN
bool serverSpace(const QString &mountPoint, quint64 *size, quint64 *available)
{
    const std::wstring root = QDir::toNativeSeparators(mountPoint + QLatin1Char('/')).toStdWString();
    ULARGE_INTEGER free, total;
    if (!GetDiskFreeSpaceExW(root.c_str(), &free, &total, nullptr))
        return false;
    *size = total.QuadPart;
    *available = free.QuadPart;
    return true;
}
#endif

bool mayWait(const QString &path)
{
    return isSlowPath(path) || !serverMount(path).isEmpty();
}

bool serverAnswers(const QString &mountPoint)
{
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
    struct Question {
        QSemaphore answered;
        bool known = false;   // the answer came (guarded by the mutex)
        qint64 took = 0;      // … after this time (ms)
        QElapsedTimer since;  // … from its start, later from the answer on
    };
    static QMutex mutex;
    static QHash<QString, QSharedPointer<Question>> questions;
    static QThreadPool *pool = nullptr; // its own: threads that wait for a dead server stay away from the others
    QSharedPointer<Question> question;
    {
        const QMutexLocker lock(&mutex);
        if (!pool) {
            pool = new QThreadPool;
            pool->setMaxThreadCount(32);
        }
        question = questions.value(mountPoint);
        if (question && !question->known)
            return false; // still waiting
        if (question && question->since.elapsed() < 2000)
            return question->took < 500; // one that is awake, but far too busy to be waited for
        question = QSharedPointer<Question>::create();
        question->since.start();
        questions.insert(mountPoint, question);
    }
    QtConcurrent::run(pool, [question, mountPoint]() {
#ifdef Q_OS_WIN
        GetFileAttributesW(QDir::toNativeSeparators(mountPoint + QLatin1Char('/')).toStdWString().c_str());
#else
        struct stat st;
        ::stat(QFile::encodeName(mountPoint).constData(), &st);
#endif
        {
            const QMutexLocker lock(&mutex);
            question->known = true;
            question->took = question->since.restart();
        }
        question->answered.release();
    });
    return question->answered.tryAcquire(1, 200);
#else
    Q_UNUSED(mountPoint)
    return true;
#endif
}

bool isGvfsPath(const QString &path)
{
    static const QString gvfs = []() {
        if (qEnvironmentVariableIsEmpty("XDG_RUNTIME_DIR"))
            return QString();
        const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        return runtime.isEmpty() ? QString() : runtime + QLatin1String("/gvfs/");
    }();
    return !gvfs.isEmpty() && path.startsWith(gvfs) && path.length() > gvfs.length();
}

QString mountRoot(const QString &path)
{
    for (const QString &b : bases()) {
        if (!path.startsWith(b))
            continue;
        const int slash = path.indexOf(QLatin1Char('/'), b.length());
        return slash < 0 ? path : path.left(slash);
    }
    return QString();
}

bool isCloudRoot(const QString &path)
{
    QString p = path;
    while (p.length() > 1 && p.endsWith(QLatin1Char('/')))
        p.chop(1);
    for (const QString &b : cloudBases()) {
        if (p.startsWith(b) && p.length() > b.length() && p.indexOf(QLatin1Char('/'), b.length()) < 0)
            return true;
    }
    return false;
}

void setCurrentDir(const QString &path)
{
#ifdef Q_OS_WIN
    Q_UNUSED(path);
    PaneroPaths::leaveStartFolder();
#else
    QDir::setCurrent(mayWait(path) ? QDir::homePath() : path);
#endif
}

void prefetchListings(const QStringList &dirs, int max)
{
    const int generation = ++s_generation;
    // not in gvfs (phones, cameras, shares): listing ahead warms no cache there, and
    // a phone answers one request at a time, so the folder the user opens next
    // would wait behind the others
    if (dirs.isEmpty() || isGvfsPath(dirs.first()))
        return;
    QThreadPool *pool = prefetchPool();
    pool->clear(); // folders of the previous folder that did not start yet
    for (const QString &d : dirs.mid(0, max)) {
        QtConcurrent::run(pool, [d, generation]() {
            if (generation != s_generation)
                return; // the user went somewhere else
            // opendir/readdir only: no stat, no file opens
            DIR *dir = ::opendir(QFile::encodeName(d).constData());
            if (!dir)
                return;
            while (::readdir(dir) != nullptr) {
            }
            ::closedir(dir);
        });
    }
}

void setRevalidator(const Revalidator &r)
{
    revalidator() = r;
}

bool revalidate(const QString &dir, QObject *context, const std::function<void()> &done)
{
    return revalidator() && revalidator()(dir, context, done);
}
void setNameProvider(const NameProvider &provider)
{
    nameProvider() = provider;
}

static Mounter &mounter()
{
    static Mounter m;
    return m;
}

void setMounter(const Mounter &m)
{
    mounter() = m;
}

bool ensureMounted(const QString &path, QObject *context, const std::function<void(bool)> &done)
{
    return mounter() && mounter()(path, context, done);
}

static LocalChecker &localChecker()
{
    static LocalChecker c;
    return c;
}

void setLocalChecker(const LocalChecker &checker)
{
    localChecker() = checker;
}

bool isAvailableLocally(const QString &path, qint64 expectedSize)
{
    return localChecker() && localChecker()(path, expectedSize);
}

QString displayName(const QString &mountRoot)
{
    return nameProvider() ? nameProvider()(mountRoot) : QString();
}
} // namespace PaneroSlowPaths

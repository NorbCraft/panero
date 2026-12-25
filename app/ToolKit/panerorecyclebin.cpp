/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerorecyclebin.h"

#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>

#include <KI18n/KLocalizedString>

#include <limits>

#ifdef Q_OS_WIN
#include <windows.h>
#include <sddl.h>
#include <shlobj.h>
#endif

namespace
{
// 100 ns intervals between 1601-01-01 and 1970-01-01
constexpr qint64 FileTimeEpochOffset = 116444736000000000LL;

QDateTime fromFileTime(qint64 fileTime)
{
    return QDateTime::fromMSecsSinceEpoch((fileTime - FileTimeEpochOffset) / 10000, Qt::UTC);
}

qint64 toFileTime(const QDateTime &time)
{
    return time.toMSecsSinceEpoch() * 10000 + FileTimeEpochOffset;
}

/// Windows paths on every platform (the record parser is tested on Linux too)
QString backslashes(QString path)
{
    return path.replace(QLatin1Char('/'), QLatin1Char('\\'));
}

QString normalized(const QString &path)
{
    QString p = QDir::cleanPath(QString(path).replace(QLatin1Char('\\'), QLatin1Char('/')));
    return p.toLower();
}
} // namespace

bool PaneroRecycleBin::parseInfo(const QByteArray &data, Info *info)
{
    if (data.size() < 24)
        return false;
    const auto *d = reinterpret_cast<const uchar *>(data.constData());
    const qint64 version = qFromLittleEndian<qint64>(d);
    const qint64 size = qFromLittleEndian<qint64>(d + 8);
    const qint64 fileTime = qFromLittleEndian<qint64>(d + 16);
    QString path;
    if (version == 1) {
        // fixed MAX_PATH UTF-16 buffer
        if (data.size() < 24 + 2 * 260)
            return false;
        path = QString::fromUtf16(reinterpret_cast<const char16_t *>(d + 24), 260);
    } else if (version == 2) {
        if (data.size() < 28)
            return false;
        const qint32 chars = qFromLittleEndian<qint32>(d + 24);
        if (chars <= 0 || chars > 32768 || data.size() < 28 + 2 * chars)
            return false;
        path = QString::fromUtf16(reinterpret_cast<const char16_t *>(d + 28), chars);
    } else {
        return false;
    }
    const int nul = path.indexOf(QChar(0));
    if (nul >= 0)
        path.truncate(nul);
    if (path.isEmpty())
        return false;
    if (info) {
        info->originalPath = path;
        info->size = size;
        info->deletedAt = fromFileTime(fileTime);
    }
    return true;
}

QByteArray PaneroRecycleBin::makeInfo(const Info &info)
{
    QByteArray out(28, '\0');
    auto *d = reinterpret_cast<uchar *>(out.data());
    qToLittleEndian<qint64>(2, d);
    qToLittleEndian<qint64>(info.size, d + 8);
    qToLittleEndian<qint64>(toFileTime(info.deletedAt), d + 16);
    const QString path = info.originalPath + QChar(0);
    qToLittleEndian<qint32>(path.size(), d + 24);
    out.append(reinterpret_cast<const char *>(path.utf16()), path.size() * 2);
    return out;
}

QString PaneroRecycleBin::infoPathFor(const QString &recycledPath)
{
    const QString native = backslashes(recycledPath);
    const int slash = native.lastIndexOf(QLatin1Char('\\'));
    const QString name = native.mid(slash + 1);
    if (!name.startsWith(QLatin1String("$R")) || name.size() < 3)
        return QString();
    return native.left(slash + 1) + QLatin1String("$I") + name.mid(2);
}

bool PaneroRecycleBin::matches(const Info &info, const Item &item)
{
    if (normalized(info.originalPath) != normalized(item.originalPath))
        return false;
    if (!item.deletedAt.isValid() || !info.deletedAt.isValid())
        return true;
    // Panero takes its time when the move finished; Windows when it started
    return qAbs(info.deletedAt.secsTo(item.deletedAt)) <= 10 * 60;
}

#ifdef Q_OS_WIN
namespace
{
QString currentUserSid()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return QString();
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    QByteArray buffer(int(size), '\0');
    QString sid;
    if (size && GetTokenInformation(token, TokenUser, buffer.data(), size, &size)) {
        auto *user = reinterpret_cast<TOKEN_USER *>(buffer.data());
        LPWSTR text = nullptr;
        if (ConvertSidToStringSidW(user->User.Sid, &text)) {
            sid = QString::fromWCharArray(text);
            LocalFree(text);
        }
    }
    CloseHandle(token);
    return sid;
}

bool readInfo(const QString &infoPath, PaneroRecycleBin::Info *info)
{
    QFile file(infoPath);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    return PaneroRecycleBin::parseInfo(file.read(70000), info);
}
} // namespace
#endif

QString PaneroRecycleBin::findRecycled(const Item &item)
{
#ifdef Q_OS_WIN
    const QString native = QDir::toNativeSeparators(item.originalPath);
    const QString sid = currentUserSid();
    if (sid.isEmpty())
        return QString();
    // the item's drive, and the profile's for what came from a drive without a Recycle Bin
    QStringList roots;
    if (native.size() >= 3 && native.at(1) == QLatin1Char(':'))
        roots << native.left(3).toUpper(); // only drive letters have a Recycle Bin folder
    const QString home = QDir::toNativeSeparators(QDir::homePath()).left(3).toUpper();
    if (!roots.contains(home))
        roots << home;
    QString best;
    qint64 bestDistance = std::numeric_limits<qint64>::max();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (const QString &root : qAsConst(roots)) {
        QDirIterator it(root + QLatin1String("$Recycle.Bin\\") + sid, {QStringLiteral("$I*")}, QDir::Files | QDir::Hidden | QDir::System);
        while (it.hasNext()) {
            const QString infoPath = QDir::toNativeSeparators(it.next());
            Info info;
            if (!readInfo(infoPath, &info) || !matches(info, item))
                continue;
            const QString recycled = infoPath.left(infoPath.lastIndexOf(QLatin1Char('\\')) + 1) + QLatin1String("$R")
                + infoPath.mid(infoPath.lastIndexOf(QLatin1Char('\\')) + 3);
            if (!QFileInfo::exists(recycled))
                continue;
            // without a time: the newest
            const qint64 distance = qAbs(info.deletedAt.msecsTo(item.deletedAt.isValid() ? item.deletedAt : now));
            if (distance < bestDistance) {
                bestDistance = distance;
                best = recycled;
            }
        }
    }
    return best;
#else
    Q_UNUSED(item)
    return QString();
#endif
}

bool PaneroRecycleBin::moveThere(const QString &path, Item *item)
{
    QString recycled;
    if (!QFile::moveToTrash(path, &recycled))
        return false;
    if (item)
        *item = Item{QDir::toNativeSeparators(path), QDir::toNativeSeparators(recycled), QDateTime::currentDateTimeUtc()};
    return true;
}

QString PaneroRecycleBin::keepCopy(const QString &path, Item *item)
{
#ifdef Q_OS_WIN
    // Windows moves a copy with the file's name there; then the record gets the real place, for
    // Explorer's Restore. The copy is made on the file's drive. A drive without a Recycle Bin
    // (a USB stick, a share): on the drive of the profile.
    const QFileInfo file(path);
    const QString folders[] = {file.absolutePath() + QStringLiteral("/.panero-kept-XXXXXX"), QDir::tempPath() + QStringLiteral("/panero-kept-XXXXXX")};
    QString reason;
    for (const QString &folder : folders) {
        QTemporaryDir dir(folder);
        const QString copy = dir.filePath(file.fileName());
        if (!dir.isValid() || !CopyFileW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(path).utf16()), reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(copy).utf16()), TRUE)) {
            reason = dir.isValid() ? qt_error_string(int(GetLastError())) : dir.errorString();
            continue;
        }
        Item made;
        if (!moveThere(copy, &made)) {
            reason = i18n("This drive has no Recycle Bin.");
            continue;
        }
        if (made.recycledPath.isEmpty())
            made.recycledPath = findRecycled(made);
        const QString record = infoPathFor(made.recycledPath);
        Info info;
        if (!record.isEmpty() && readInfo(record, &info)) {
            info.originalPath = QDir::toNativeSeparators(file.absoluteFilePath());
            // (written over it: the record is hidden, and Windows opens no hidden file to make it anew)
            QFile out(record);
            const QByteArray data = makeInfo(info);
            if (!out.open(QIODevice::ReadWrite | QIODevice::ExistingOnly) || out.write(data) != data.size() || !out.resize(data.size()))
                qWarning() << "Panero: the copy of" << path << "is in the Recycle Bin, but its record could not be changed";
        }
        made.originalPath = info.originalPath.isEmpty() ? QDir::toNativeSeparators(file.absoluteFilePath()) : info.originalPath;
        if (item)
            *item = made;
        return QString();
    }
    return reason;
#else
    Q_UNUSED(path)
    Q_UNUSED(item)
    return QStringLiteral("The Recycle Bin is only available on Windows.");
#endif
}

QString PaneroRecycleBin::restore(const Item &item)
{
#ifdef Q_OS_WIN
    QString recycled = QDir::toNativeSeparators(item.recycledPath);
    Info info;
    bool found = !recycled.isEmpty() && QFileInfo::exists(recycled) && readInfo(infoPathFor(recycled), &info)
        && matches(info, item);
    if (!found) {
        recycled = findRecycled(item);
        found = !recycled.isEmpty() && readInfo(infoPathFor(recycled), &info);
    }
    if (!found)
        return i18n("%1 is no longer in the Recycle Bin.", QDir::toNativeSeparators(item.originalPath));
    const QString original = QDir::toNativeSeparators(item.originalPath);
    if (QFileInfo::exists(original) || QFileInfo(original).isSymLink())
        return i18n("%1 already exists.", original);
    QDir().mkpath(QFileInfo(original).absolutePath());
    // (from the profile's drive to a USB stick: a copy)
    if (!MoveFileExW(reinterpret_cast<LPCWSTR>(recycled.utf16()), reinterpret_cast<LPCWSTR>(original.utf16()), MOVEFILE_COPY_ALLOWED)) {
        const DWORD error = GetLastError();
        return i18n("%1 could not be restored (error %2).", original, error);
    }
    const QString infoPath = infoPathFor(recycled);
    if (!DeleteFileW(reinterpret_cast<LPCWSTR>(infoPath.utf16())))
        qWarning() << "Panero: restored" << original << "but could not remove" << infoPath;
    // Explorer windows showing the Recycle Bin or the folder update themselves
    SHChangeNotify(QFileInfo(original).isDir() ? SHCNE_MKDIR : SHCNE_CREATE, SHCNF_PATHW,
                   reinterpret_cast<LPCWSTR>(original.utf16()), nullptr);
    SHChangeNotify(QFileInfo(original).isDir() ? SHCNE_RMDIR : SHCNE_DELETE, SHCNF_PATHW,
                   reinterpret_cast<LPCWSTR>(recycled.utf16()), nullptr);
    return QString();
#else
    Q_UNUSED(item)
    return QStringLiteral("The Recycle Bin is only available on Windows.");
#endif
}

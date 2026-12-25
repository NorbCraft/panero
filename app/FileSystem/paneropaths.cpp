/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropaths.h"
#include "../panerowording.h"
#include "paneroslowpaths.h"

#include <KLocalizedString>

#include <QDir>
#include <QFileInfo>
#include <QStorageInfo>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

QString PaneroPaths::local(const QString &path)
{
    const QString clean = QDir::cleanPath(path);
#ifdef Q_OS_WIN
    return QDir::toNativeSeparators(clean); // (Windows has no "~")
#else
    const QString home = QDir::cleanPath(QDir::homePath());
    if (clean == home)
        return QStringLiteral("~");
    return clean.startsWith(home + QLatin1Char('/')) ? QLatin1Char('~') + clean.mid(home.size()) : clean;
#endif
}

QString PaneroPaths::pathOf(const QUrl &url)
{
    QString path = QDir::cleanPath(url.toLocalFile());
#ifdef Q_OS_WIN
    if (path.size() == 2 && path.at(1) == QLatin1Char(':'))
        path += QLatin1Char('/');
#endif
    return path;
}

QString PaneroPaths::typed(const QString &text)
{
    QString path = QDir::fromNativeSeparators(text);
    if (path == QLatin1String("~") || path.startsWith(QLatin1String("~/"))) {
        path = QDir::homePath() + path.mid(1);
#ifdef Q_OS_WIN
    } else if (path.size() > 1 && path.at(1) == QLatin1Char(':') && path.at(0).unicode() < 128 && path.at(0).isLetter()) {
        if (path.size() == 2 || path.at(2) != QLatin1Char('/'))
            path.insert(2, QLatin1Char('/')); // "D:" is the drive, not the program's folder on it
    } else if (path.startsWith(QLatin1Char('/')) && !path.startsWith(QLatin1String("//"))) {
        path = QDir::rootPath() + path.mid(1); // "\\Windows": on the drive of Windows
#endif
    } else if (!path.startsWith(QLatin1Char('/'))) {
        return QString();
    }
    return QDir::cleanPath(path);
}

namespace
{
QString s_startFolder; // set by leaveStartFolder(), once
}

QString PaneroPaths::startFolder()
{
    return s_startFolder.isEmpty() ? QDir::currentPath() : s_startFolder;
}

void PaneroPaths::leaveStartFolder()
{
#ifdef Q_OS_WIN
    if (s_startFolder.isEmpty()) {
        s_startFolder = QDir::currentPath();
        // what the Command Prompt that started Panero remembers for each drive ("=D:")
        for (wchar_t drive = L'A'; drive <= L'Z'; ++drive) {
            const wchar_t name[] = {L'=', drive, L':', 0};
            SetEnvironmentVariableW(name, nullptr);
        }
    }
    QDir::setCurrent(QDir::rootPath());
#endif
}

QUrl PaneroPaths::share(const QString &text)
{
    QString path = text.trimmed();
    if (path.startsWith(QLatin1String("smb:"), Qt::CaseInsensitive) || path.startsWith(QLatin1String("file:"), Qt::CaseInsensitive))
        path = QUrl::fromPercentEncoding(path.mid(path.indexOf(QLatin1Char(':')) + 1).toUtf8());
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (path.startsWith(QLatin1Char('/')))
        path.remove(0, 1);
    while (path.endsWith(QLatin1Char('/')))
        path.chop(1);
    const int slash = path.indexOf(QLatin1Char('/'));
    if (slash < 1 || path.at(slash + 1) == QLatin1Char('/') || path.left(slash).contains(QLatin1Char(':')) || path.left(slash).contains(QLatin1Char(' ')))
        return QUrl(); // no folder, a drive ("C:/Data"), no name of a computer
    return QUrl::fromLocalFile(QStringLiteral("//") + path);
}

QUrl PaneroPaths::fromText(const QString &text, const QString &workingFolder)
{
#ifdef Q_OS_WIN
    const QString place = typed(text);
    if (!place.isEmpty())
        return QUrl::fromLocalFile(place);
#endif
    const QString path = text.startsWith(QLatin1String("file:/")) ? QUrl(text).toLocalFile() : text;
    if (path.startsWith(QLatin1Char('/')) && PaneroSlowPaths::mayWait(path))
        return QUrl::fromLocalFile(QDir::cleanPath(path));
    return QUrl::fromUserInput(text, workingFolder, QUrl::AssumeLocalFile);
}

namespace
{
bool isArchiveScheme(const QString &scheme)
{
    static const QStringList schemes = {QStringLiteral("krarc"), QStringLiteral("zip"), QStringLiteral("tar"),
                                        QStringLiteral("iso"),   QStringLiteral("gzip"), QStringLiteral("bzip2"),
                                        QStringLiteral("xz"),    QStringLiteral("lzma"), QStringLiteral("ar")};
    return schemes.contains(scheme);
}
}

QString PaneroPaths::placeName(const QString &scheme)
{
    if (scheme == QLatin1String("trash"))
        return PANERO_TEXT(i18n("Trash"), i18n("Recycle Bin"));
    if (scheme == QLatin1String("virt"))
        return i18nc("the place of search results and other lists of files", "Lists");
    return isArchiveScheme(scheme) ? QStringLiteral("/") : QString();
}

namespace
{
/// The path of an archive's address is one of the disk: "/home/me/a.zip/sub", on Windows
/// "/C:/Data/a.zip/sub" for "C:/Data/a.zip/sub", which no file function takes with that slash.
QUrl onDisk(const QUrl &archive)
{
    QUrl url;
    url.setScheme(QStringLiteral("file"));
    url.setPath(archive.path());
    return url;
}
}

QUrl PaneroPaths::outOfArchive(const QUrl &url)
{
    if (!isArchiveScheme(url.scheme()))
        return url;
    const QUrl folder = onDisk(url);
    return QFileInfo(folder.toLocalFile()).isDir() ? folder : url;
}

QString PaneroPaths::display(const QUrl &url)
{
    if (url.isLocalFile() || isArchiveScheme(url.scheme()))
        return local(url.isLocalFile() ? url.toLocalFile() : onDisk(url).toLocalFile());
    const QString place = placeName(url.scheme());
    if (place.isEmpty())
        return url.toDisplayString(QUrl::PreferLocalFile);
    QString path = url.path();
    while (path.startsWith(QLatin1Char('/')))
        path.remove(0, 1);
    if (url.scheme() == QLatin1String("trash")) { // "0-Old/notes.txt": which trash, then the name
        const int dash = path.indexOf(QLatin1Char('-'));
        bool number = false;
        path.left(dash).toInt(&number);
        if (dash > 0 && number)
            path.remove(0, dash + 1);
    }
    return path.isEmpty() ? place : url.scheme() == QLatin1String("virt") ? path : place + QLatin1Char('/') + path;
}

namespace
{
/// Of an archive's address: the folder of the disk that the archive is in.
QString folderAround(const QUrl &archive)
{
    QString path = QDir::cleanPath(onDisk(archive).toLocalFile());
    if (!PaneroSlowPaths::isSlowPath(path)) {
        for (QString above; !QFileInfo(path).isDir(); path = above) {
            above = QFileInfo(path).path();
            if (above == path) // "/", or on Windows a drive that is gone
                break;
        }
    }
    return path;
}
}

QString PaneroPaths::mountPoint(const QUrl &url)
{
    const bool archive = isArchiveScheme(url.scheme());
    if (!archive && !url.isLocalFile())
        return QString();
    const QString path = archive ? folderAround(url) : pathOf(url);
    // a cloud drive: its top folder (and no statfs: a network request there); nor is a server asked
    const QString cloudRoot = PaneroSlowPaths::mountRoot(path);
    const QString root = cloudRoot.isEmpty() ? PaneroSlowPaths::serverMount(path) : cloudRoot;
    return root.isEmpty() ? QStorageInfo(path).rootPath() : root;
}

QString PaneroPaths::shortPlace(const QUrl &url)
{
    if (url.isLocalFile() || isArchiveScheme(url.scheme()))
        return QString();
    if (url.scheme() == QLatin1String("afc")) // (its host is a long number)
        return i18n("iPhone");
    if (!url.host().isEmpty())
        return url.host();
    if (url.scheme() == QLatin1String("mtp")) { // "mtp:/Galaxy S24/Internal storage/…"
        const QString phone = url.path().section(QLatin1Char('/'), 1, 1);
        return phone.isEmpty() ? i18n("Phones") : phone;
    }
    const QString place = placeName(url.scheme());
    return place.isEmpty() ? url.scheme() + QLatin1Char(':') : place;
}

QUrl PaneroPaths::homeOrDriveRoot(const QUrl &url)
{
    if (!url.isValid() || url.scheme().isEmpty()) // e.g. a new tab that has no folder yet
        return QUrl::fromLocalFile(QDir::cleanPath(QDir::homePath()));
    // An archive opened as a folder (krarc:/home/me/a.zip/sub): its path is a
    // local path, and "krarc:/" itself is no folder (KIO reports "does not
    // exist"). The tree shows the local folders the archive is in.
    if (isArchiveScheme(url.scheme()))
        return homeOrDriveRoot(QUrl::fromLocalFile(folderAround(url)));
    // Krusader's virtual folders (search results, virt:/) are no KIO folders
    if (url.scheme() == QLatin1String("virt"))
        return QUrl::fromLocalFile(QDir::cleanPath(QDir::homePath()));
    if (!url.isLocalFile()) {
        QUrl root = url;
        root.setPath(QStringLiteral("/"));
        root.setQuery(QString());
        root.setFragment(QString());
        return root;
    }
    const QString path = pathOf(url);
    // a cloud drive: its top folder (and no statfs: a network request there)
    const QString cloudRoot = PaneroSlowPaths::mountRoot(path);
    if (!cloudRoot.isEmpty())
        return QUrl::fromLocalFile(cloudRoot);
    const QString home = QDir::cleanPath(QDir::homePath());
    if (path == home || path.startsWith(home + QLatin1Char('/')))
        return QUrl::fromLocalFile(home);
    const QString server = PaneroSlowPaths::serverMount(path); // (nor is a server asked)
    const QString mountPoint = server.isEmpty() ? QStorageInfo(path).rootPath() : server;
    return QUrl::fromLocalFile(mountPoint.isEmpty() ? QDir::rootPath() : mountPoint);
}

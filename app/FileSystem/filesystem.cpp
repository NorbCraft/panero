/*
    SPDX-FileCopyrightText: 2000 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2000 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "filesystem.h"
#include "paneropaths.h"
#include "paneroslowpaths.h"

#include <memory>

// QtCore
#include <QDebug>
#include <QDir>
#include <QList>
// QtWidgets
#include <qplatformdefs.h>

#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>
#include <KIO/JobUiDelegate>
#include <KWidgetsAddons/KMessageBox>

#include <algorithm>
#include <cstdio>
#include <QFile>
#include <QTimer>

#include "fileitem.h"
#include "krpermhandler.h"
#include "../defaults.h"
#include "../krglobal.h"
#include "../Dialogs/panerodeletequestion.h"
#include "../JobMan/jobman.h"
#include "../JobMan/krjob.h"

FileSystem::FileSystem() : DirListerInterface(nullptr), _isRefreshing(false) {}

FileSystem::~FileSystem()
{
    clear(_fileItems);
    // please don't remove this line. This informs the view about deleting the file items.
    emit cleared();
}

QList<QUrl> FileSystem::getUrls(const QStringList &names) const
{
    QList<QUrl> urls;
    for (const QString& name : names) {
        urls.append(getUrl(name));
    }
    return urls;
}

FileItem *FileSystem::getFileItem(const QString &name) const
{
    if (FileItem *item = _fileItems.value(name))
        return item;
    return _previousItems ? _previousItems->value(name) : nullptr;
}

void FileSystem::cancelRefresh()
{
    if (_refreshJob)
        _refreshJob->kill(KJob::EmitResult);
}

void FileSystem::dispose()
{
    if (!_refreshDepth) {
        deleteLater();
        return;
    }
    _disposed = true; // scanOrRefresh() deletes it at its end
    cancelRefresh();
}

FileSystem::Hold::Hold(FileSystem *fileSystem) : _fileSystem(fileSystem)
{
    if (_fileSystem)
        ++_fileSystem->_holds;
}

FileSystem::Hold::~Hold()
{
    if (!_fileSystem || --_fileSystem->_holds > 0 || !_fileSystem->_refreshPutOff)
        return;
    // a little later: a rename that has just begun reads the folder itself when it is done
    FileSystem *fileSystem = _fileSystem;
    QTimer::singleShot(300, fileSystem, [fileSystem]() {
        if (fileSystem->_refreshPutOff)
            fileSystem->refresh();
    });
}

bool FileSystem::Hold::changed() const
{
    return _fileSystem && _fileSystem->_refreshPutOff;
}

bool FileSystem::putOff()
{
    if (_holds > 0)
        _refreshPutOff = true;
    return _holds > 0;
}

KIO::filesize_t FileSystem::totalSize() const
{
    KIO::filesize_t temp = 0;
    for (FileItem *item : _fileItems.values()) {
        if (!item->isDir() && item->getName() != "." && item->getName() != "..") {
            temp += item->getSize();
        }
    }

    return temp;
}

QUrl FileSystem::ensureTrailingSlash(const QUrl &url)
{
    if (url.path().endsWith('/')) {
        return url;
    }

    QUrl adjustedUrl(url);
    adjustedUrl.setPath(adjustedUrl.path() + '/');
    return adjustedUrl;
}

QUrl FileSystem::preferLocalUrl(const QUrl &url){
    if (url.isEmpty() || !url.scheme().isEmpty())
        return url;

    QUrl adjustedUrl = url;
    adjustedUrl.setScheme("file");
    return adjustedUrl;
}

bool FileSystem::scanOrRefresh(const QUrl &directory, bool onlyScan)
{
    qDebug() << "from current dir=" << _currentDirectory.toDisplayString()
             << "; to=" << directory.toDisplayString();
    if (_isRefreshing || _disposed) {
        // NOTE: this does not happen (unless async)";
        return false;
    }

    // workaround for krarc: find out if transition to local fs is wanted and adjust URL manually
    const QUrl url = _currentDirectory.scheme() == "krarc" ? PaneroPaths::outOfArchive(directory) : directory;

    const bool dirChange = !url.isEmpty() && cleanUrl(url) != _currentDirectory;
    if (!dirChange && putOff())
        return true;
    if (_refreshPutOff && qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: folder read after it was put off\n");
    _refreshPutOff = false;

    const QUrl toRefresh =
            dirChange ? url.adjusted(QUrl::NormalizePathSegments) : _currentDirectory;
    if (!toRefresh.isValid()) {
        emit error(i18n("Malformed URL:\n%1", toRefresh.toDisplayString()));
        return false;
    }

    _isRefreshing = true;
    _cancelled = false;
    ++_refreshDepth;

    _leftOut = 0;
    FileItemDict tempFileItems(_fileItems); // old file items are still used during refresh
    _fileItems.clear();
    // the view shows them until the directory is read; a slow one is read while the user goes
    // on: a menu or a key then asks for an item by its name (it got none and Panero crashed)
    const FileItemDict *const outerPreviousItems = _previousItems;
    _previousItems = dirChange ? nullptr : &tempFileItems;
    const auto finish = [this, &tempFileItems, outerPreviousItems]() {
        _previousItems = outerPreviousItems;
        clear(tempFileItems);
        --_refreshDepth;
        if (_disposed && !_refreshDepth)
            deleteLater();
    };
    if (dirChange)
        // show an empty directory while loading the new one and clear selection
        emit cleared();

    const bool refreshed = refreshInternal(toRefresh, onlyScan) && !_disposed;
    _isRefreshing = false;

    if (!refreshed) {
        // cleanup and abort
        if (!dirChange)
            emit cleared();
        finish();
        return false;
    }

    emit scanDone(dirChange);
    finish();
    if (_disposed)
        return false;

    updateFilesystemInfo();

    return true;
}

void FileSystem::deleteFiles(const QList<QUrl> &urls, bool moveToTrash)
{
    krJobMan->manageJob(createDeleteJob(urls, moveToTrash));
}

KrJob *FileSystem::createDeleteJob(const QList<QUrl> &urls, bool moveToTrash)
{
    // (Windows: KrJob moves local files to the Recycle Bin in a worker thread, PaneroRecycleJob)
    KrJob *krJob = KrJob::createDeleteJob(urls, moveToTrash);
    connect(krJob, &KrJob::started, this, [=](KIO::Job *job) {
        connectJobToSources(job, urls);
    });

    if (moveToTrash) {
        // update destination: the trash bin (in case a panel/tab is showing it)
        connect(krJob, &KrJob::started, this, [=](KIO::Job *job) {
            // Note: the "trash" protocol should always have only one "/" after the "scheme:" part
            connect(job, &KIO::Job::result, this, [=](KJob *done) {
                if (!KrJob::trashRefused(done->error())) {
                    emit fileSystemChanged(QUrl("trash:/"), false);
                    return;
                }
                // Panero (D-060 B3, upstream 6713c4132): the Trash refused these items (too
                // large for it, or none there: the panel checks that before, D-045 B16, but
                // not every place says so in advance). Never deleted without asking: the
                // question, after the job has ended.
                const auto kind = done->error() == KIO::ERR_TRASH_FILE_TOO_LARGE ? PaneroDeleteQuestion::TooLargeForTrash
                                                                                 : PaneroDeleteQuestion::NoTrash;
                QTimer::singleShot(0, this, [this, urls, kind]() {
                    QStringList names;
                    for (const QUrl &url : urls)
                        names << url.fileName();
                    if (PaneroDeleteQuestion::ask(krMainWindow, kind, names))
                        deleteFiles(urls, false);
                });
            });
        });
    }

    return krJob;
}

void FileSystem::connectJobToSources(KJob *job, const QList<QUrl>& urls)
{
    if (!urls.isEmpty()) {
        // TODO we assume that all files were in the same directory and only emit one signal for
        // the directory of the first file URL (all subdirectories of parent are notified)
        const QUrl url = urls.first().adjusted(QUrl::RemoveFilename);
        connect(job, &KIO::Job::result, this, [=]() { emit fileSystemChanged(url, true); });
    }
}

void FileSystem::connectJobToDestination(KJob *job, const QUrl &destination)
{
    connect(job, &KIO::Job::result, this, [=]() { emit fileSystemChanged(destination, false); });
    // (additional) direct refresh if on local fs because watcher is too slow
    const bool refresh = cleanUrl(destination) == _currentDirectory && isLocal();
    connect(job, &KIO::Job::result, this, [=](KJob* job) { slotJobResult(job, refresh); });
}

bool FileSystem::showHiddenFiles()
{
    const KConfigGroup gl(krConfig, "Look&Feel");
    return gl.readEntry("Show Hidden", _ShowHidden);
}

void FileSystem::addFileItem(FileItem *item)
{
    _fileItems.insert(item->getName(), item);
}

FileItem *FileSystem::createLocalFileItem(const QString &name, const QString &directory, bool virt)
{
    return createFileItemFromStat(statLocalFile(name, directory), directory, virt);
}

QString FileSystem::cannotOpen(const QString &folder, int code)
{
    const QString path = PaneroPaths::local(folder);
    if (code == EACCES || code == EPERM)
        return i18n("You do not have permission to open the folder %1.", path);
    return code ? i18nc("%2: the system's reason", "Cannot open the folder %1: %2", path, qt_error_string(code))
                : i18n("Cannot open the folder %1.", path);
}

FileSystem::LocalStat FileSystem::statLocalFile(const QString &name, const QString &directory)
{
    const QDir dir = QDir(directory);
    const QString path = dir.filePath(name);
    const QByteArray pathByteArray = path.toLocal8Bit();
    LocalStat s;
    s.name = name;

#ifdef Q_OS_WIN
    // Windows: QFileInfo (Unicode paths). Symbolic links and junctions are links;
    // .lnk shortcuts are ordinary files, as in Explorer and Total Commander.
    Q_UNUSED(pathByteArray)
    const QFileInfo fi(path);
    s.isLink = fi.isSymbolicLink();
    if (!fi.exists() && !s.isLink)
        return s;
    s.ok = true;
    s.isDir = fi.isDir();
    if (s.isLink) {
        s.linkDestination = fi.symLinkTarget();
        s.brokenLink = !QFileInfo::exists(s.linkDestination);
    }
    s.size = s.isDir ? 0 : KIO::filesize_t(fi.size());
    s.mode = (s.isDir ? S_IFDIR | 0755 : S_IFREG | 0644);
    if (!fi.isWritable())
        s.mode &= ~mode_t(0222);
    if (s.isLink)
        s.mode = (s.mode & ~mode_t(0170000)) | S_IFLNK;
    const auto secs = [](const QDateTime &t) { return t.isValid() ? time_t(t.toSecsSinceEpoch()) : time_t(-1); };
    s.mtime = secs(fi.lastModified());
    s.ctime = secs(fi.metadataChangeTime());
    s.atime = secs(fi.lastRead());
    s.btime = secs(fi.birthTime());
    s.uid = uid_t(-1);
    s.gid = gid_t(-1);
    return s;
#else

    // read file status; in case of error create a "broken" file item
    QT_STATBUF stat_p;
    memset(&stat_p, 0, sizeof(stat_p));
    if (QT_LSTAT(pathByteArray.data(), &stat_p) < 0)
        return s;
    s.ok = true;
    s.size = stat_p.st_size;
    s.isDir = S_ISDIR(stat_p.st_mode);
    s.isLink = S_ISLNK(stat_p.st_mode);
    s.mode = stat_p.st_mode;
    s.mtime = stat_p.st_mtime;
    s.ctime = stat_p.st_ctime;
    s.atime = stat_p.st_atime;
    s.uid = stat_p.st_uid;
    s.gid = stat_p.st_gid;

    // for links, read link destination and determine whether it's broken or not
    if (s.isLink) {
        s.linkDestination = readLinkSafely(pathByteArray.data());

        if (s.linkDestination.isNull()) {
            s.brokenLink = true;
        }
        else {
            const QFileInfo linkFile(dir, s.linkDestination);
            const QString server = PaneroSlowPaths::serverMount(linkFile.absoluteFilePath());
            if (!server.isEmpty() && !PaneroSlowPaths::serverAnswers(server))
                s.isDir = true; // nobody knows now: such links lead to folders most of the time
            else if (!linkFile.exists())
                s.brokenLink = true;
            else if (linkFile.isDir())
                s.isDir = true;
        }
    }
    return s;
#endif
}

FileItem *FileSystem::createFileItemFromStat(const LocalStat &s, const QString &directory, bool virt)
{
    const QString path = QDir(directory).filePath(s.name);
    const QString fileItemName = virt ? path : s.name;
    const QUrl fileItemUrl = QUrl::fromLocalFile(path);
    if (!s.ok)
        return FileItem::createBroken(fileItemName, fileItemUrl);

    // TODO use statx available in glibc >= 2.28 supporting creation time (btime) and more

    // create normal file item
    return new FileItem(fileItemName, fileItemUrl, s.isDir,
                        s.size, s.mode,
                        s.mtime, s.ctime, s.atime, s.btime,
                        s.uid, s.gid, QString(), QString(),
                        s.isLink, s.linkDestination, s.brokenLink);
}

QString FileSystem::readLinkSafely(const char *path)
{
#ifdef Q_OS_WIN
    const QString target = QFileInfo(QString::fromLocal8Bit(path)).symLinkTarget();
    return target.isEmpty() ? QString() : target;
#else
    // inspired by the areadlink_with_size function from gnulib, which is used for coreutils
    // idea: start with a small buffer and gradually increase it as we discover it wasn't enough

    QT_OFF_T bufferSize = 1024; // start with 1 KiB
    QT_OFF_T maxBufferSize = std::numeric_limits<QT_OFF_T>::max();

    while (true) {
        // try to read the link
        std::unique_ptr<char[]> buffer(new char[bufferSize]);
        auto nBytesRead = readlink(path, buffer.get(), bufferSize);

        // should never happen, asserted by the readlink
        if (nBytesRead > bufferSize) {
            return QString();
        }

        // read failure
        if (nBytesRead < 0) {
            qDebug() << "Failed to read the link " << path;
            return QString();
        }

        // read success
        if (nBytesRead < bufferSize || nBytesRead == maxBufferSize) {
            return QString::fromLocal8Bit(buffer.get(), static_cast<int>(nBytesRead));
        }

        // increase the buffer and retry again
        // bufferSize < maxBufferSize is implied from previous checks
        if (bufferSize <= maxBufferSize / 2) {
            bufferSize *= 2;
        }
        else {
            bufferSize = maxBufferSize;
        }
    }
#endif
}

FileItem *FileSystem::createFileItemFromKIO(const KIO::UDSEntry &entry, const QUrl &directory, bool virt)
{
    const KFileItem kfi(entry, directory, true, true);

    const QString name = kfi.name();
    // ignore un-needed entries
    if (name.isEmpty() || name == "." || name == "..") {
        return nullptr;
    }

    const QString localPath = kfi.localPath();
    // Panero: items listed from trash:/ keep their trash:/ URL (KIO also reports their
    // local path inside ~/.local/share/Trash). With the local path, the context menu did
    // not recognise them as trashed (no Restore / Empty Trash) and operations bypassed
    // the trash worker.
    const bool fromTrash = directory.scheme() == QLatin1String("trash");
    const QUrl url = (!localPath.isEmpty() && !fromTrash) ? QUrl::fromLocalFile(localPath) : kfi.url();
    const QString fname = virt ? url.toDisplayString() : name;

    // get file statistics...
    const time_t mtime = kfi.time(KFileItem::ModificationTime).toTime_t();
    const time_t atime = kfi.time(KFileItem::AccessTime).toTime_t();
    const mode_t mode = kfi.mode() | kfi.permissions();
    const QDateTime creationTime = kfi.time(KFileItem::CreationTime);
    const time_t btime = creationTime.isValid() ? creationTime.toTime_t() : (time_t) -1;

    // NOTE: we could get the mimetype (and file icon) from the kfileitem here but this is very
    // slow. Instead, the file item class has it's own (faster) way to determine the file type.

    // NOTE: "broken link" flag is always false, checking link destination existence is
    // considered to be too expensive
    return new FileItem(fname, url, kfi.isDir(),
                     kfi.size(), mode,
                     mtime, -1, atime, btime,
                     (uid_t) -1, (gid_t) -1, kfi.user(), kfi.group(),
                     kfi.isLink(), kfi.linkDest(), false,
                     kfi.ACL().asString(), kfi.defaultACL().asString());
}

void FileSystem::slotJobResult(KJob *job, bool refresh)
{
    if (job->error() && job->uiDelegate()) {
        // show errors for modifying operations as popup (works always)
        job->uiDelegate()->showErrorMessage();
    }

    if (refresh) {
        FileSystem::refresh();
    }
}

void FileSystem::clear(FileItemDict &fileItems)
{
    QHashIterator<QString, FileItem *> lit(fileItems);
    while (lit.hasNext()) {
        delete lit.next().value();
    }
    fileItems.clear();
}

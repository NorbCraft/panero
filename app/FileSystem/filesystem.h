/*
    SPDX-FileCopyrightText: 2000 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2000 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef FILESYSTEM_H
#define FILESYSTEM_H

#include "dirlisterinterface.h"
#include "paneropaths.h"
#include "paneroslowpaths.h"

#include <sys/types.h>

// QtCore
#include <QDir>
#include <QHash>
#include <QList>
#include <QString>
#include <QPointer>
// QtGui
#include <QDropEvent>
// QtWidgets
#include <QWidget>

#include <KIO/CopyJob>
namespace KIO { class DropJob; }
#include <KIO/DirectorySizeJob>

#include "../JobMan/jobman.h"

class FileItem;

/**
 * An abstract filesystem. Use the implementations of this class for all file operations.
 *
 * It represents a directory and gives access to its files. All common file operations
 * are supported. Methods with absolute URL as argument can be used independently from the current
 * directory. Otherwise - if the methods argument is a file name - the operation is performed inside
 * the current directory.
 *
 * Notification signals are emitted if the directory content may have been changed.
 */
class FileSystem : public DirListerInterface
{
    Q_OBJECT
public:

    enum FS_TYPE {
        /// Virtual filesystem. Krusaders custom virt:/ protocol
        FS_VIRTUAL,
        /// Filesystem supporting all KIO protocols (file:/, ftp:/, smb:/, etc.)
        FS_DEFAULT
    };

    FileSystem();
    ~FileSystem() override;

    // DirListerInterface implementation
    inline QList<FileItem *> fileItems() const override { return _fileItems.values(); }
    inline unsigned long numFileItems() const override { return _fileItems.count(); }
    int numLeftOut() const override { return _leftOut; }
    inline bool isRoot() const override {
#ifdef Q_OS_WIN
        // "C:/", "//server/share": nothing is above them
        if (_currentDirectory.isLocalFile()) {
            const QString place = PaneroPaths::pathOf(_currentDirectory);
            const QString server = PaneroSlowPaths::serverMount(place);
            return server.isEmpty() ? QDir(place).isRoot() : place.compare(QDir::cleanPath(server), Qt::CaseInsensitive) == 0;
        }
#endif
        const QString path = _currentDirectory.path();
        // Panero: the top folder of a cloud drive is the root while browsing it
        return path.isEmpty() || path == "/"
            || (_currentDirectory.isLocalFile() && PaneroSlowPaths::isCloudRoot(path));
    }

    /// Copy (copy, move or link) files in this filesystem.
    /// Destination is absolute URL. May implemented async. Panero: @p madeFolders were made
    /// for it (KrJob::setMadeFolders).
    virtual void copyFiles(const QList<QUrl> &urls, const QUrl &destination,
                           KIO::CopyJob::CopyMode mode = KIO::CopyJob::Copy,
                           bool showProgressInfo = true,
                           JobMan::StartMode startMode = JobMan::Default,
                           const QList<QUrl> &madeFolders = QList<QUrl>()) = 0;
    /// Handle file dropping in this filesystem. Destination is absolute URL. May implemented async.
    /// Panero: returns the drop job (its copy starts after the drop menu), or nullptr when the
    /// files were handled at once.
    virtual KIO::DropJob *dropFiles(const QUrl &destination, QDropEvent *event, QWidget *targetWidget) = 0;

    /// Copy (copy, move or link) files to the current filesystem directory or to "dir", the
    /// directory name relative to the current dir. May implemented async.
    virtual void addFiles(const QList<QUrl> &fileUrls, KIO::CopyJob::CopyMode mode,
                          const QString &dir = "") = 0;
    /// Create a new directory in the current directory. May implemented async.
    virtual void mkDir(const QString &name) = 0;
    /// Rename file/directory in the current directory. May implemented async.
    virtual void rename(const QString &fileName, const QString &newName) = 0;

    /// Return an absolute URL for a single file/directory name in the current directory - with no
    /// trailing slash.
    virtual QUrl getUrl(const QString &name) const = 0;
    /// Return a list of URLs for multiple files/directories in the current directory.
    QList<QUrl> getUrls(const QStringList &names) const;
    /// Return true if all files can be moved to trash, else false.
    virtual bool canMoveToTrash(const QStringList &fileNames) const = 0;

    /// Return the filesystem mount point of the current directory. Empty string by default.
    virtual QString mountPoint() const { return QString(); }
    /// Returns true if this filesystem implementation does not need to be notified about changes in the
    /// current directory. Else false.
    virtual bool hasAutoUpdate() const { return false; }
    /// Notify this filesystem that the filesystem info of the current directory may have changed.
    virtual void updateFilesystemInfo() {}
    /// With hasAutoUpdate(): Panero has changed the folder; read it again if that was not seen yet.
    virtual void catchUp() {}

    /**
     * Scan all files and directories in a directory and create the file items for them. Blocking.
     *
     * @param directory if given, the lister tries to change to this directory, else the old
     * directory is refreshed
     * @return true if scan was successful, else (not implemented, scan failed or refresh job
     * was killed) false.
     */
    bool scanDir(const QUrl &directory = QUrl()) { return scanOrRefresh(directory, false); }

    /// Change or refresh the current directory and scan it. Blocking.
    /// Returns true if directory was scanned. Returns false if failed or scan job was killed.
    bool refresh(const QUrl &directory = QUrl()) { return scanOrRefresh(directory, false); }

    /// Returns the current directory path of this filesystem.
    inline QUrl currentDirectory() const { return _currentDirectory; }
    /// Return the file item for a file name in the current directory. Or 0 if not found.
    /// While the same directory is read again, the items the view still shows are found too.
    FileItem *getFileItem(const QString &name) const;
    /// The total size of all files in the current directory (only valid after scan).
    // TODO unused
    KIO::filesize_t totalSize() const;
    /// Return the filesystem type.
    inline FS_TYPE type() const { return _type; }
    /// Return true if the current directory is local (without recognizing mount points).
    inline bool isLocal() const { return _currentDirectory.isLocalFile(); }
    /// Return true if the current directory is a remote (network) location.
    inline bool isRemote() const {
        const QString sc = _currentDirectory.scheme();
        return (sc == "fish" || sc == "ftp" || sc == "sftp" || sc == "nfs" || sc == "smb"
                || sc == "webdav");
    }
    /// Returns true if this filesystem is currently refreshing the current directory.
    inline bool isRefreshing() const { return _isRefreshing; }
    /// The last refresh failed because the user cancelled a question (an archive's password).
    bool wasCancelled() const { return _cancelled; }

    /// Stop a running refresh, also one that is not announced by refreshJobStarted() yet; it
    /// returns false to its caller.
    void cancelRefresh();
    /// Give this filesystem up; use it in place of deleteLater(). A refresh waits in an event
    /// loop of its own (a cloud folder, a server), so the object could be deleted inside its
    /// own function: a running refresh is stopped first and the object deleted when it is out.
    void dispose();

    /// Keeps the folder as it is shown while the user works on one of its entries (types a new
    /// name, has its menu open): a change on the disk would give them another entry. The folder
    /// is read again once the last hold is gone. Another folder is opened all the same.
    class Hold
    {
    public:
        explicit Hold(FileSystem *fileSystem);
        ~Hold();
        Hold(const Hold &) = delete;
        Hold &operator=(const Hold &) = delete;
        /// The folder has changed since then.
        bool changed() const;

    private:
        QPointer<FileSystem> _fileSystem;
    };

    /// Delete or trash arbitrary files. Implemented async. Universal refresh not fully implemented.
    void deleteFiles(const QList<QUrl> &urls, bool moveToTrash);
    /// Make the same delete job with filesystem refresh hooks, before it starts.
    KrJob *createDeleteJob(const QList<QUrl> &urls, bool moveToTrash);

    /// Return the input URL with a trailing slash if absent.
    static QUrl ensureTrailingSlash(const QUrl &url);
    /// Return the input URL without trailing slash.
    static QUrl cleanUrl(const QUrl &url) {
        return url.adjusted(QUrl::StripTrailingSlash);
    }
    /// Add 'file' scheme to non-empty URL without scheme
    static QUrl preferLocalUrl(const QUrl &url);

    /// Return a file item for a local file inside a directory
    static FileItem *createLocalFileItem(const QString &name, const QString &directory,
                                   bool virt = false);
    /// Status of a local file, read without creating a file item. Thread-safe
    /// (Panero: cloud folders are read in a worker thread).
    struct LocalStat {
        QString name;
        bool ok = false;
        bool isDir = false;
        bool isLink = false;
        bool brokenLink = false;
        KIO::filesize_t size = 0;
        mode_t mode = 0;
        time_t mtime = 0, ctime = 0, atime = 0;
        time_t btime = -1; ///< creation time; only known on Windows
        uid_t uid = 0;
        gid_t gid = 0;
        QString linkDestination;
    };
    static LocalStat statLocalFile(const QString &name, const QString &directory);
    /// Why the folder @p path cannot be opened, in words (@p code: errno).
    static QString cannotOpen(const QString &path, int code);
    /// The file item for a status from statLocalFile() (GUI thread only).
    static FileItem *createFileItemFromStat(const LocalStat &stat, const QString &directory,
                                            bool virt = false);
    /// Return a file item for a KIO result. Returns 0 if entry is not needed
    static FileItem *createFileItemFromKIO(const KIO::UDSEntry &entry, const QUrl &directory,
                                     bool virt = false);

    /// Read a symlink with an extra precaution
    static QString readLinkSafely(const char *path);

    /// Set the parent window to be used for dialogs
    void setParentWindow(QWidget *widget) { parentWindow = widget; }

signals:
    /// Emitted when this filesystem is currently refreshing the filesystem directory.
    void refreshJobStarted(KIO::Job *job);
    /// Emitted when an error occurred in this filesystem during refresh.
    void error(const QString &msg);
    /// Emitted when the content of a directory was changed by this filesystem.
    void fileSystemChanged(const QUrl &directory, bool removed);
    /// Emitted when the information for the filesystem of the current directory changed.
    /// Information is either
    /// * 'metaInfo': a displayable string about the fs, empty by default, OR
    /// * 'fsType', 'total' and 'free': filesystem type, size and free space,
    ///   empty string or 0 by default
    void fileSystemInfoChanged(const QString &metaInfo,  const QString &fsType,
                               KIO::filesize_t total, KIO::filesize_t free);
    /// Emitted before a directory path is opened for reading. Used for automounting.
    void aboutToOpenDir(const QString &path);

protected:
    /// Fill the filesystem dictionary with file items, must be implemented for each filesystem.
    virtual bool refreshInternal(const QUrl &origin, bool stayInDir) = 0;

    /// Connect the result signal of a file operation job - source URLs.
    void connectJobToSources(KJob *job, const QList<QUrl>& urls);
    /// Connect the result signal of a file operation job - destination URL.
    void connectJobToDestination(KJob *job, const QUrl &destination);
    /// Returns true if showing hidden files is set in config.
    bool showHiddenFiles();
    /// Add a new file item to the internal dictionary (while refreshing).
    void addFileItem(FileItem *item);

    FS_TYPE _type;          // the filesystem type.
    QUrl _currentDirectory; // the path or file the filesystem originates from.
    bool _isRefreshing;     // true if filesystem is busy with refreshing
    bool _cancelled = false; // see wasCancelled()
    int _leftOut = 0;        // hidden files not in the list, see numLeftOut()
    QPointer<QWidget> parentWindow;
    QPointer<KJob> _refreshJob; ///< the job refreshInternal() waits for, for cancelRefresh()
    /// True when nobody uses this filesystem any more: refreshInternal() ends early.
    bool isDisposed() const { return _disposed; }
    /// True when the folder must stay as it is shown (see Hold): it is read later.
    bool putOff();

protected slots:
    /// Handle result after job (except when refreshing!) finished
    void slotJobResult(KJob *job, bool refresh);

private:
    typedef QHash<QString, FileItem *> FileItemDict;

    // optional TODO: add an async version of this
    bool scanOrRefresh(const QUrl &directory, bool onlyScan);

    /// Delete and clear file items.
    void clear(FileItemDict &fileItems);

    FileItemDict _fileItems;  // the list of files in the current dictionary
    const FileItemDict *_previousItems = nullptr; // while the same directory is read again: the items still shown
    int _refreshDepth = 0;  // scanOrRefresh() calls that are running (a redirection makes a second one)
    bool _disposed = false;
    int _holds = 0;              // see Hold
    bool _refreshPutOff = false; // the folder has changed since the first hold
};

#endif

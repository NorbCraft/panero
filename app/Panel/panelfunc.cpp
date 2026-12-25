/*
    SPDX-FileCopyrightText: 2000 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2000 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panelfunc.h"
#include "../FileSystem/paneropaths.h"
#include "../Dialogs/paneromessage.h"
#include "../Dialogs/paneropopup.h"
#include "../Dialogs/paneropopupparts.h"
#include "../Dialogs/panerodeletequestion.h"
#include "paneroportaldrag.h"
#ifndef Q_OS_WIN // cloud drives are Linux-only (rclone, FUSE)
#include "../Cloud/panerocloud.h"
#include "../Cloud/panerooffline.h"
#endif
#include "../panerowording.h"

// QtCore
#include <algorithm>
#include <QPointer>
#include <QEventLoop>
#include <QList>
#include <QMimeData>
#include <QMimeDatabase>
#include <QDir>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QTemporaryFile>
#include <QSet>
#include <QUrl>
// QtGui
#include <QClipboard>
#include <QDrag>
// QtWidgets
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTimer>

#include <KArchive/KTar>
#include <KConfigCore/KDesktopFile>
#include <KCoreAddons/KJobTrackerInterface>
#include <KCoreAddons/KProcess>
#include <KCoreAddons/KShell>
#include <KCoreAddons/KUrlMimeData>
#include <KI18n/KLocalizedString>
#include <KIO/JobUiDelegateFactory>
#include <KIO/DesktopExecParser>
#include <KIO/JobUiDelegate>

#include <kio_version.h>
#include <KIO/CommandLauncherJob>
#include <KIO/OpenUrlJob>
#include <KIO/MkdirJob>
#include <KJobWidgets>

#include <KIOCore/KProtocolInfo>
#include <KIOWidgets/KDesktopFileActions>
#include <KIOWidgets/KOpenWithDialog>
#include <KIOWidgets/KPropertiesDialog>
#include <KIOWidgets/KRun>

#include <kservice_version.h>
#include <KService/KApplicationTrader>

#include <KWidgetsAddons/KCursor>
#include <KWidgetsAddons/KMessageBox>
#include <KWidgetsAddons/KToggleAction>

#include "dirhistoryqueue.h"
#include "../JobMan/paneroadminjob.h"
#include "../JobMan/paneronewfolder.h"
#include "../JobMan/jobman.h"
#include "../JobMan/krjob.h"
#include "../JobMan/paneroactivity.h"
#include "krerrordisplay.h"
#include "krsearchbar.h"
#include "listpanel.h"
#include "listpanelactions.h"
#include "PanelView/krview.h"
#include "PanelView/krviewitem.h"
#include "../krglobal.h"
#include "../krslots.h"
#include "../krusaderview.h"
#include "../kractions.h"
#include "../defaults.h"
#include "../abstractpanelmanager.h"
#include "../ImageViewer/paneroimageviewer.h"
#include "../panerophotorotation.h"
#include "../panerorecent.h"
#include "../panerosendmail.h"
#include "../ToolKit/paneroaccess.h"
#include "../ToolKit/paneronewfiles.h"
#include "../ToolKit/panerosafewriter.h"
#include "../ToolKit/panerotypeactions.h"
#include "../ToolKit/panerowinopen.h"
#include "../Tools/panerotools.h"
#include "../paneroviewercontroller.h"
#include "../panelmanager.h"
#include "../krservices.h"
#include "../Archive/krarchandler.h"
#include "../Archive/packjob.h"
#include "../FileSystem/fileitem.h"
#include "../FileSystem/virtualfilesystem.h"
#include "../FileSystem/krpermhandler.h"
#include "../FileSystem/filesystemprovider.h"
#include "../FileSystem/sizecalculator.h"
#include "../Dialogs/krdialogs.h"
#include "../Dialogs/panerocompresspopup.h"
#include "../Dialogs/paneroconnectpopup.h"
#include "../Dialogs/paneropropertiespopup.h"
#include "../Dialogs/panerocopypopup.h"
#include "../Dialogs/krpleasewait.h"
#include "../Dialogs/krspwidgets.h"
#include "../Dialogs/checksumdlg.h"
#include "../panerofileopener.h"
#include "../MountMan/kmountman.h"
#ifndef Q_OS_WIN
#include "../Cloud/panerocloud.h" // cloud drives are Linux-only (rclone, FUSE)
#include "../Cloud/panerooffline.h"
#endif
#include "../FileSystem/paneroslowpaths.h"
#ifdef Q_OS_WIN
#include "panerowinshell.h"
#endif

QPointer<ListPanelFunc> ListPanelFunc::copyToClipboardOrigin;

ListPanelFunc::ListPanelFunc(ListPanel *parent) : QObject(parent),
        panel(parent), fileSystemP(nullptr), urlManuallyEntered(false),
        _isPaused(true), _refreshAfterPaused(true), _quickSizeCalculator(nullptr)
{
    history = new DirHistoryQueue(panel);
    delayTimer.setSingleShot(true);
    connect(&delayTimer, &QTimer::timeout, this, &ListPanelFunc::doRefresh);
}

ListPanelFunc::~ListPanelFunc()
{
    if (fileSystemP) {
        fileSystemP->dispose();
    }
    delete history;
    if (_quickSizeCalculator)
        _quickSizeCalculator->deleteLater();
}

bool ListPanelFunc::isSyncing(const QUrl &url)
{
    if(otherFunc()->otherFunc() == this &&
       panel->otherPanel()->gui->syncBrowseButton->isChecked() &&
       !otherFunc()->syncURL.isEmpty() &&
       otherFunc()->syncURL == url)
        return true;

    return false;
}

void ListPanelFunc::openFileNameInternal(const QString &name, bool externallyExecutable)
{
    if (name == "..") {
        dirUp();
        return;
    }

    FileItem *fileitem = files()->getFileItem(name);
    if (fileitem == nullptr)
        return;

    QUrl url = files()->getUrl(name);

    if (fileitem->isDir()) {
        panel->view->setNameToMakeCurrent(QString());
        openUrl(url);
        return;
    }

#ifndef Q_OS_WIN
    // Panero: native Google Docs/Sheets/Slides on a Google Drive open in the browser
    if (externallyExecutable && url.isLocalFile()
        && PaneroCloud::instance()->openGoogleDocument(krMainWindow, url.toLocalFile(), qint64(fileitem->getSize())))
        return;
#endif

    QString mime = fileitem->getMime();

    QUrl arcPath = browsableArchivePath(name);
    if (!arcPath.isEmpty()) {
        bool browseAsDirectory = !externallyExecutable
                || (KConfigGroup(krConfig, "Archives").readEntry("ArchivesAsDirectories", _ArchivesAsDirectories)
                && (KrArcHandler::arcSupported(mime) || KrServices::isoSupported(mime)));
        if (browseAsDirectory) {
            openUrl(arcPath);
            return;
        }
    }

    if (externallyExecutable && PaneroWinOpen::open(url, krMainWindow)) {
        unselectAfterOperation();
        return;
    }

    if (externallyExecutable) {
        if (mime == QLatin1String("application/x-desktop")) {
            // KJob jobs will delete themselves when they finish (see kjob.h for more info)
            auto *job = new KIO::OpenUrlJob(url, this);
            job->start();
            unselectAfterOperation();
            return;
        }
        if (KRun::isExecutableFile(url, mime)) {
            runCommand(KShell::quoteArg(url.path()));
            unselectAfterOperation();
            return;
        }

        KService::Ptr service = KApplicationTrader::preferredService(mime);
        if(service) {
            runService(*service, QList<QUrl>() << url);
            return;
        }

        displayOpenWithDialog(QList<QUrl>() << url);
    }
}

QUrl ListPanelFunc::cleanPath(const QUrl &urlIn)
{
    QUrl url = urlIn;
    url.setPath(QDir::cleanPath(url.path()));
    if (!url.isValid() || url.isRelative()) {
        if (url.url() == "~")
            url = QUrl::fromLocalFile(QDir::homePath());
        else if (!url.url().startsWith('/')) {
            // possible relative URL - translate to full URL
            url = files()->currentDirectory();
            url.setPath(url.path() + '/' + urlIn.path());
        }
    }
    url.setPath(QDir::cleanPath(url.path()));
    return url;
}

void ListPanelFunc::openUrl(const QUrl &url, const QString& nameToMakeCurrent,
                            bool manuallyEntered)
{
    qDebug() << "URL=" << url.toDisplayString() << "; name to current=" << nameToMakeCurrent;
    if (panel->syncBrowseButton->isChecked()) {
        //do sync-browse stuff....
        if(syncURL.isEmpty())
            syncURL = panel->otherPanel()->virtualPath();

        QString relative = QDir(panel->virtualPath().path() + '/').relativeFilePath(url.path());
        syncURL.setPath(QDir::cleanPath(syncURL.path() + '/' + relative));
        panel->otherPanel()->gui->setTabState(ListPanel::TabState::DEFAULT);
        otherFunc()->openUrlInternal(syncURL, nameToMakeCurrent, false, false);
    }
    openUrlInternal(url, nameToMakeCurrent, false, manuallyEntered);
}

void ListPanelFunc::openAlone(const QUrl &url)
{
    openUrlInternal(url, QString(), false, false);
}

void ListPanelFunc::openUrlInternal(const QUrl &url, const QString& nameToMakeCurrent,
                                    bool immediately, bool manuallyEntered)
{
    QUrl cleanUrl = cleanPath(url);
#ifndef Q_OS_WIN
    // Panero: a folder kept on this device opens as its local copy (R10)
    if (cleanUrl.isLocalFile()) {
        const QString local = cleanUrl.toLocalFile();
        const QString redirected = PaneroOffline::instance()->redirect(local);
        if (redirected != local)
            cleanUrl = QUrl::fromLocalFile(redirected);
    }
#endif

    if (panel->isLocked() &&
            !files()->currentDirectory().matches(cleanUrl, QUrl::StripTrailingSlash)) {
        panel->_manager->newTab(url);
        urlManuallyEntered = false;
        return;
    }

    urlManuallyEntered = manuallyEntered;

    const QString currentItem = history->currentUrl().path() == cleanUrl.path()
                                ? history->currentItem()
                                : nameToMakeCurrent;

    panel->view->setNameToMakeCurrent(nameToMakeCurrent);
    history->add(cleanUrl, currentItem);

    if(immediately)
        doRefresh();
    else
        refresh();
}

void ListPanelFunc::reloadByUser()
{
#ifndef Q_OS_WIN
    const QUrl dir = files()->currentDirectory();
    if (dir.isLocalFile()) {
        // cloud drive: read this folder again from the provider first (only
        // this folder; the rest of the drive's listings stay in memory)
        if (PaneroCloud::instance()->refreshFolder(dir.toLocalFile(), this, [this]() { refresh(); }))
            return;
        PaneroCloud::instance()->flushDirectoryCache(dir.toLocalFile());
    }
#endif
    refresh();
}

void ListPanelFunc::refresh()
{
    panel->cancelProgress();
    delayTimer.start(0); // to avoid qApp->processEvents() deadlock situation
}

void ListPanelFunc::doRefresh()
{
    delayTimer.stop();

    if (_isPaused) {
        _refreshAfterPaused = true;
        // simulate refresh
        panel->slotStartUpdate(true);
        return;
    } else {
        _refreshAfterPaused = false;
    }

    const QUrl url = history->currentUrl();

    // Panero: a folder of a cloud drive that is not connected yet (Panero was
    // restarted while a panel was there): connect the drive, then open it
    // (before, the folder did not exist yet and the panel showed an error)
    if (url.isLocalFile()) {
        QPointer<ListPanelFunc> self(this);
        if (PaneroSlowPaths::ensureMounted(url.toLocalFile(), this, [self](bool ok) {
                if (!self)
                    return;
                if (ok)
                    self->refresh();
                else
                    self->openUrl(QUrl::fromLocalFile(QDir::homePath()));
            })) {
            panel->setNavigatorUrl(url);
            return;
        }
    }

    if(!url.isValid()) {
        panel->slotStartUpdate(true);  // refresh the panel
        urlManuallyEntered = false;
        return;
    }

    panel->cancelProgress();

    // if we are not refreshing to current URL
    const bool isEqualUrl = files()->currentDirectory().matches(url, QUrl::StripTrailingSlash);

    if (!isEqualUrl) {
        panel->setCursor(Qt::WaitCursor);
        panel->view->clearSavedSelection();
    }

    if (panel->fileSystemError) {
        panel->fileSystemError->hide();
    }

    panel->setNavigatorUrl(url);

    // may get a new filesystem for this url
    FileSystem *fileSystem = FileSystemProvider::instance().getFilesystem(url, files());
    fileSystem->setParentWindow(krMainWindow);
    connect(fileSystem, &FileSystem::aboutToOpenDir, &krMtMan, &KMountMan::autoMount, Qt::DirectConnection);
    if (fileSystem != fileSystemP) {
        panel->view->setFiles(nullptr);

        // disconnect older signals
        disconnect(fileSystemP, nullptr, panel, nullptr);

        fileSystemP->dispose();
        fileSystemP = fileSystem; // v != 0 so this is safe
    } else {
        if (fileSystemP->isRefreshing()) {
            // TODO remove busy waiting here
            delayTimer.start(100); /* if filesystem is busy try refreshing later */
            return;
        }
    }
    // (re)connect filesystem signals
    disconnect(files(), nullptr, panel, nullptr);
    connect(files(), &DirListerInterface::scanDone, panel, &ListPanel::slotStartUpdate);
    connect(files(), &FileSystem::fileSystemInfoChanged, panel, &ListPanel::updateFilesystemStats);
    connect(files(), &FileSystem::refreshJobStarted, panel, &ListPanel::slotRefreshJobStarted);
    connect(files(), &FileSystem::error, panel, &ListPanel::slotFilesystemError);

    panel->view->setFiles(files());

    if (!isEqualUrl || !panel->view->getCurrentKrViewItem()) {
        // set current item after refresh from history, if there is none yet
        panel->view->setNameToMakeCurrent(history->currentItem());
    }

    // workaround for detecting panel deletion while filesystem is refreshing
    QPointer<ListPanel> panelSave = panel;
    // NOTE: this is blocking. Returns false on error or interruption (cancel requested or panel
    // was deleted)
    QElapsedTimer scanTime;
    scanTime.start();
    const bool scanned = fileSystemP->refresh(url);
    if (!panelSave || fileSystem != fileSystemP)
        return; // the panel is closed, or went on to a place with another filesystem
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: panel %s shows %s ok=%d ms=%lld\n", panel->isLeft() ? "left" : "right",
                qPrintable((scanned ? fileSystemP->currentDirectory() : url).toString()), int(scanned), scanTime.elapsed());
    if (scanned) {
        // update the history and address bar, as the actual url might differ from the one requested
        history->setCurrentUrl(fileSystemP->currentDirectory());
        panel->setNavigatorUrl(fileSystemP->currentDirectory());
    }

    panel->view->setNameToMakeCurrent(QString());

    panel->setCursor(Qt::ArrowCursor);

    // on local file system change the working directory (Panero: not into a
    // cloud/network mount, where chdir() can freeze the window)
    if (files()->isLocal())
        PaneroSlowPaths::setCurrentDir(KrServices::urlToLocalPath(files()->currentDirectory()));

    // see if the open url operation failed, and if so,
    // put the attempted url in the navigator bar and let the user change it
    if (!scanned) {
        if (fileSystemP->wasCancelled()) { // back to where the panel was, on the archive
            const QUrl back = history->canGoBack() ? history->goBack() : KIO::upUrl(url);
            urlManuallyEntered = false;
            openUrl(back, url.adjusted(QUrl::StripTrailingSlash).fileName());
            return;
        }
        if(isSyncing(url))
            panel->otherPanel()->gui->syncBrowseButton->setChecked(false);
        else if(urlManuallyEntered) {
            panel->setNavigatorUrl(url);
            if(panel == ACTIVE_PANEL)
                panel->editLocation();
        }
    }

    if(otherFunc()->otherFunc() == this)  // not true if our tab is not active
        otherFunc()->syncURL = QUrl();

    urlManuallyEntered = false;

    refreshActions();
}

void ListPanelFunc::setPaused(bool paused) {
    if (paused == _isPaused)
        return;
    _isPaused = paused;

    // TODO: disable refresh() in local file system when paused

    if (!_isPaused && _refreshAfterPaused)
        refresh();
}

namespace
{
// Panero (D-059): the folder named in a pop-up's heading ("In “Sample”")
QString placeName(const QUrl &url)
{
    const QString name = url.adjusted(QUrl::StripTrailingSlash).fileName();
    return name.isEmpty() ? url.toDisplayString(QUrl::PreferLocalFile) : name;
}
} // namespace

void ListPanelFunc::redirectLink()
{
    if (!files()->isLocal()) {
        PaneroMessage::error(krMainWindow, i18n("You can edit links only on local file systems"));
        return;
    }

    FileItem *fileitem = files()->getFileItem(panel->getCurrentName());
    if (!fileitem)
        return;

    // (the folder may be read again while the question waits: nothing of the item after it)
    const QString name = fileitem->getName();
#ifdef Q_OS_WIN
    const QString file = fileitem->getUrl().toLocalFile();
#else
    const QString file = fileitem->getUrl().path();
#endif
    const QString currentLink = fileitem->getSymDest();
    if (currentLink.isEmpty()) {
        PaneroMessage::error(krMainWindow, i18n("The current file is not a link, so it cannot be redirected."));
        return;
    }

    // ask the user for a new destination (Panero: a pop-up, D-059 P1)
    bool ok = false;
    PaneroFieldPopup ask(krMainWindow, i18n("Redirect “%1”", name), i18n("The link points to:"),
                         QIcon::fromTheme(QStringLiteral("insert-link")));
    ask.field()->setText(currentLink);
    ask.setVerb(i18n("Redirect"), QIcon::fromTheme(QStringLiteral("insert-link")));
    QString newLink = ask.ask(&ok);

    // if the user canceled - quit
    if (!ok || newLink == currentLink)
        return;
#ifdef Q_OS_WIN
    if (!QFile::remove(file)) {
        PaneroMessage::error(krMainWindow, i18n("Cannot remove old link: %1", file));
        return;
    }
    if (!PaneroWinShell::createSymlink(newLink, file)) {
        PaneroMessage::error(krMainWindow, i18n("Failed to create a new link: %1", file));
        return;
    }
#else
    // the new link is made under a hidden name first and then takes the old one's place in one
    // step: when anything fails, the old link is still there (review 8-17)
    const QByteArray staged = QFile::encodeName(PaneroNewFiles::stagedName(QFileInfo(file).path(), QStringLiteral("link"), QStringLiteral("tmp")));
    if (symlink(QFile::encodeName(newLink).constData(), staged.constData()) == -1) {
        PaneroMessage::error(krMainWindow, i18n("The link “%1” was not changed.\n%2", name, qt_error_string(errno)));
        return;
    }
    if (::rename(staged.constData(), QFile::encodeName(file).constData()) == -1) {
        const QString reason = qt_error_string(errno);
        unlink(staged.constData());
        PaneroMessage::error(krMainWindow, i18n("The link “%1” was not changed.\n%2", name, reason));
        return;
    }
#endif
}

void ListPanelFunc::krlink(bool sym)
{
    if (!files()->isLocal()) {
        PaneroMessage::error(krMainWindow, i18n("You can create links only on local file systems"));
        return;
    }

    QString name = panel->getCurrentName();

    // ask the new link name (Panero: a pop-up, D-059 P1; the name must be new here)
    bool ok = false;
    PaneroFieldPopup ask(krMainWindow, sym ? i18n("New symbolic link to “%1”", name) : i18n("New hard link to “%1”", name),
                         i18n("In “%1”", placeName(files()->currentDirectory())), QIcon::fromTheme(QStringLiteral("insert-link")));
    ask.field()->setText(name);
    ask.field()->setPlaceholderText(i18n("Link name"));
    ask.setVerb(i18n("Create"), QIcon::fromTheme(QStringLiteral("insert-link")));
    ask.setCheck([this](const QString &text) {
        if (text.startsWith(QLatin1Char('/')))
            return QString(); // a link somewhere else
        return PaneroPopupParts::nameProblem(text, files()->getFileItem(text.trimmed()) != nullptr, false);
    });
    ask.selectBaseName();
    QString linkName = ask.ask(&ok).trimmed();

    // if the user canceled - quit
    if (!ok || linkName == name)
        return;

#ifdef Q_OS_WIN
    if (QDir::isRelativePath(linkName))
        linkName = files()->currentDirectory().toLocalFile() + '/' + linkName;
    name = files()->getUrl(name).toLocalFile();
    if (!(sym ? PaneroWinShell::createSymlink(name, linkName) : PaneroWinShell::createHardLink(name, linkName)))
        PaneroMessage::error(krMainWindow, sym ? i18n("Failed to create a new symlink '%1' to: '%2'", linkName, name)
                                             : i18n("Failed to create a new link '%1' to '%2'", linkName, name));
    return;
#else
    // make link name and target absolute path
    if (linkName.left(1) != "/")
        linkName = files()->currentDirectory().path() + '/' + linkName;
    name = files()->getUrl(name).path();

    if (sym) {
        if (symlink(name.toLocal8Bit(), linkName.toLocal8Bit()) == -1)
            PaneroMessage::error(krMainWindow,
                               i18n("Failed to create a new symlink '%1' to: '%2'", linkName, name));
    } else {
        if (link(name.toLocal8Bit(), linkName.toLocal8Bit()) == -1)
            PaneroMessage::error(krMainWindow,
                               i18n("Failed to create a new link '%1' to '%2'", linkName, name));
    }
#endif
}

void ListPanelFunc::view()
{
    panel->searchBar->hideBarIfSearching();

    QString fileName = panel->getCurrentName();
    if (fileName.isNull())
        return;

    // if we're trying to view a directory, just exit
    FileItem *fileitem = files()->getFileItem(fileName);
    if (!fileitem || fileitem->isDir())
        return;
    if (!fileitem->isReadable()) {
        PaneroMessage::error(nullptr, i18n("No permissions to view this file."));
        return;
    }
    // Panero: supported images open in the separate viewer, PDFs in Panero PDF (D-057 F1),
    // videos and audio in Panero Player (TOOLS-SPEC §3.1), text in Panero Text (§8.1 X3).
    // (a picture with the panel's other pictures; anything else: PaneroFileOpener)
    if (!openImageViewer(fileName))
        PaneroFileOpener::view(files()->getUrl(fileName));
}

void ListPanelFunc::viewDlg()
{
    // ask the user for a url to view (Panero: a pop-up, D-059 P1)
    PaneroFieldPopup ask(krMainWindow, i18n("View a file"), i18n("A name here, a path or an address:"),
                         QIcon::fromTheme(QStringLiteral("document-preview")));
    ask.field()->setText(panel->getCurrentName());
    ask.setVerb(i18n("View"), QIcon::fromTheme(QStringLiteral("document-preview")));
    bool ok = false;
    const QString typed = ask.ask(&ok).trimmed();
    if (!ok || typed.isEmpty())
        return; // the user canceled
    QUrl dest;
    const QString place = PaneroPaths::typed(typed);
    if (!place.isEmpty()) {
        dest = QUrl::fromLocalFile(place);
    } else if (QUrl(typed).scheme().size() > 1) {
        dest = QUrl(typed);
    } else {
        dest = panel->virtualPath().adjusted(QUrl::StripTrailingSlash);
        dest.setPath(dest.path() + QLatin1Char('/') + QDir::fromNativeSeparators(typed));
    }

    PaneroFileOpener::view(dest);
}

void ListPanelFunc::terminal()
{
    SLOTS->runTerminal(panel->lastLocalPath());
}

void ListPanelFunc::editFile(const QUrl &filePath)
{
    panel->searchBar->hideBarIfSearching();

    QUrl editPath;
    if (!filePath.isEmpty()) {
        editPath = filePath;
    } else {
        const QString name = panel->getCurrentName();
        if (name.isNull())
            return;
        // a picture: Photos at Edit, with the panel's other pictures
        if (PaneroFileOpener::builtInEditor() && openImageViewer(name, ViewerStart::Edit))
            return;
        editPath = files()->getUrl(name);
    }

    if (editPath.isLocalFile()) {
        const KFileItem fileToEdit = KFileItem(editPath);

        if (fileToEdit.isDir()) {
            PaneroMessage::error(krMainWindow, i18n("You cannot edit a folder"));
            return;
        }

        if (!fileToEdit.isReadable()) {
            PaneroMessage::error(nullptr, i18n("No permissions to edit this file."));
            return;
        }

        // Panero Text, ready to edit, or the editor the user chose (Settings › Editor)
        PaneroFileOpener::edit(editPath);
    } else {
        KIO::StatJob* statJob = KIO::stat(editPath, KIO::HideProgressInfo);
        connect(statJob, &KIO::StatJob::result, this, &ListPanelFunc::slotStatEdit);
    }
}

void ListPanelFunc::askEditFile()
{
    // Panero (D-059 P1): a pop-up with a name ready to type over; a name that is already
    // here opens that file in the editor, as before
    PaneroFieldPopup ask(krMainWindow, i18n("New text file"),
                         i18n("In “%1”. It opens in the editor.", placeName(files()->currentDirectory())),
                         QIcon::fromTheme(QStringLiteral("document-new")));
    ask.setObjectName(QStringLiteral("paneroNewFile"));
    ask.field()->setText(i18nc("@item the name of a new text file", "New text file.txt"));
    ask.field()->setPlaceholderText(i18n("File name"));
    QPushButton *verb = ask.setVerb(i18n("Create"), QIcon::fromTheme(QStringLiteral("document-new")));
    ask.setCheck([](const QString &text) {
        return text.trimmed().startsWith(QLatin1Char('/')) || text.contains(QLatin1Char('/')) ? QString()
                                                                                            : PaneroPopupParts::nameProblem(text, false, false);
    });
    ask.setHint([this, verb](const QString &text) {
        const FileItem *item = files()->getFileItem(text.trimmed());
        verb->setText(item && !item->isDir() ? i18n("Edit") : i18n("Create"));
        if (item && item->isDir())
            return i18n("“%1” is a folder here.", text.trimmed());
        return item ? i18n("“%1” is already here: it opens in the editor.", text.trimmed()) : QString();
    });
    ask.selectBaseName();
    bool ok = false;
    const QString name = ask.ask(&ok).trimmed();
    if (!ok || name.isEmpty())
        return; // the user canceled
    QUrl filePath;
    if (name.startsWith(QLatin1Char('/'))) {
        filePath = QUrl::fromLocalFile(name);
    } else {
        filePath = panel->virtualPath().adjusted(QUrl::StripTrailingSlash);
        filePath.setPath(filePath.path() + QLatin1Char('/') + name);
    }
    const FileItem *existing = files()->getFileItem(name);
    if (existing && existing->isDir())
        return; // a folder of that name: nothing to create or edit

    if (filePath.isLocalFile() && !PaneroSlowPaths::isSlowPath(filePath.toLocalFile())) {
        // if the file exists, edit it instead of creating a new one
        QFile file(filePath.toLocalFile());
        if (file.exists()) {
            editFile(filePath);
            return;
        }
#ifdef Q_OS_WIN
        // where only an administrator may: an empty file is copied there, Windows asks
        auto *empty = new QTemporaryFile(this);
        if (empty->open()) {
            const QFileInfo target(file.fileName());
            const QString source = PaneroSafeWriter::release(*empty);
            KIO::Job *job = PaneroAdminJob::startIfNeeded({PaneroAdminJob::Step{PaneroAdminJob::Step::Copy, source, target.absolutePath(), target.fileName()}}, QString());
            if (job) {
                connect(job, &KJob::result, this, [this, filePath, empty](KJob *done) {
                    empty->deleteLater();
                    if (done->error() != KJob::KilledJobError)
                        slotFileCreated(done, filePath);
                });
                return;
            }
        }
        delete empty;
#endif
        // simply create a local file
        // also because KIO::CopyJob::setDefaultPermissions does not work
        if (!file.open(QIODevice::NewOnly)) {
            const QString folder = QFileInfo(file.fileName()).absolutePath();
            PaneroMessage::error(krMainWindow, QFileInfo(folder).isDir() && !PaneroAccess::mayAdd(folder)
                                     ? i18n("“%1” was not created. You are not allowed to change the folder “%2”.", QFileInfo(name).fileName(), QDir(folder).dirName())
                                     : i18n("“%1” was not created: %2", QFileInfo(name).fileName(), file.errorString()));
            return;
        }
        file.close();
        slotFileCreated(nullptr, filePath);
    } else { // (KIO asks a slow drive in a program of its own)
        KIO::StatJob* statJob = KIO::stat(filePath, KIO::HideProgressInfo);
        connect(statJob, &KIO::StatJob::result, this, &ListPanelFunc::slotStatEdit);
    }
}

void ListPanelFunc::slotStatEdit(KJob* job)
{
    if (!job)
        return;

    const KIO::StatJob *statJob = dynamic_cast<KIO::StatJob *>(job);
    const QUrl &url = statJob->url();

    if (job->error()) {
        if (job->error() == KIO::ERR_DOES_NOT_EXIST) {
            // create a new file
            auto *tempFile = new QTemporaryFile;
            tempFile->setAutoRemove(false); // done below
            tempFile->open(); // create file

            KIO::CopyJob *job = KIO::copy(QUrl::fromLocalFile(tempFile->fileName()), url);
            job->setUiDelegate(nullptr);
            job->setDefaultPermissions(true);
            connect(job, &KIO::CopyJob::result, this, [=](KJob *job) { slotFileCreated(job, url); });
            connect(job, &KIO::CopyJob::result, tempFile, &QTemporaryFile::deleteLater);
            return;
        } else {
            PaneroMessage::error(krMainWindow, job->errorString());
            return;
        }
    }

    if (statJob->statResult().isDir()) {
        PaneroMessage::error(krMainWindow, i18n("You cannot edit a folder"));
        return;
    }

    PaneroFileOpener::edit(url);
}

void ListPanelFunc::slotFileCreated(KJob *job, const QUrl filePath)
{
    if (!job || (!job->error() || job->error() == KIO::ERR_FILE_ALREADY_EXIST)) {
        PaneroFileOpener::edit(filePath);

        if (KIO::upUrl(filePath).matches(panel->virtualPath(), QUrl::StripTrailingSlash)) {
            // Panero (D-060 D1): the cursor on the new file, as on a new folder (F7)
            panel->view->setNameToMakeCurrent(filePath.fileName());
            refresh();
        }
        if (KIO::upUrl(filePath).matches(panel->otherPanel()->virtualPath(), QUrl::StripTrailingSlash)) {
            otherFunc()->refresh();
        }
    } else {
        PaneroMessage::error(krMainWindow, job->errorString());
    }
}

/// Qt reads a name that is not UTF-8 (from an old archive or computer) with "\uFFFD" in it, and
/// then finds no file of that name. One of them stopped the work on all others.
static bool cannotBeFound(const QUrl &url)
{
#ifndef Q_OS_WIN
    if (!url.isLocalFile() || !url.fileName().contains(QChar(QChar::ReplacementCharacter)))
        return false;
    QT_STATBUF st;
    return QT_LSTAT(QFile::encodeName(url.toLocalFile()).constData(), &st) != 0 && errno == ENOENT;
#else
    Q_UNUSED(url)
    return false;
#endif
}

QStringList ListPanelFunc::markedNames()
{
    QStringList names = panel->getSelectedNames();
    QStringList lost;
    for (const QString &name : qAsConst(names)) {
        if (cannotBeFound(files()->getUrl(name)))
            lost << name;
    }
    if (lost.isEmpty())
        return names;
    for (const QString &name : qAsConst(lost))
        names.removeAll(name);

    PaneroPopup popup(krMainWindow, PaneroPopup::Warning,
                      i18np("Panero cannot use a file with this name", "Panero cannot use %1 files with these names", lost.size()),
                      i18np("Its name holds characters that are not UTF-8, so the file cannot be found by its name. Rename it "
                            "in a terminal first, for example with the program “convmv”.",
                            "Their names hold characters that are not UTF-8, so the files cannot be found by their names. "
                            "Rename them in a terminal first, for example with the program “convmv”.",
                            lost.size()));
    popup.setItems(lost);
    enum { GoOn = 1, Stop };
    if (names.isEmpty()) {
        popup.addButton(i18n("Close"), QIcon(), Stop, PaneroPopup::Cancel);
        popup.run();
        return QStringList();
    }
    popup.addButton(i18n("Cancel"), QIcon(), Stop, PaneroPopup::Cancel);
    popup.addButton(i18np("Continue Without It", "Continue Without Them", lost.size()), QIcon(), GoOn, PaneroPopup::Primary);
    return popup.run() == GoOn ? names : QStringList();
}

void ListPanelFunc::copyFiles(bool enqueue, bool move)
{
    panel->searchBar->hideBarIfSearching();

    const QStringList fileNames = markedNames();
    if (fileNames.isEmpty())
        return;

    // Panero (D-059 P2): one pop-up for both modes: the folder, recent and pinned folders
    // as chips, Later (the queue). One-panel mode always asks (there is no other panel);
    // with two panels it asks unless "Confirm Copy/Move" is off in the settings.
    const bool onePanel = MAIN_VIEW && MAIN_VIEW->isOnePanel();
    const KConfigGroup group(krConfig, "Advanced");
    const bool showDialog = onePanel || (move ? group.readEntry("Confirm Move", _ConfirmMove) : group.readEntry("Confirm Copy", _ConfirmCopy));
    const bool virtualDestination = !onePanel && otherFunc()->files()->type() == FileSystem::FS_VIRTUAL;

    QUrl destination;
    QUrl newFolder; // may not be there yet
    if (showDialog) {
        int folders = 0;
        for (const QString &name : fileNames) {
            const FileItem *item = files()->getFileItem(name);
            if (item && item->isDir())
                ++folders;
        }
        // offered as chips: the hidden panel's folder and this panel's history
        QList<QUrl> visited;
        if (onePanel)
            visited << panel->otherPanel()->virtualPath();
        for (int i = 0; i < history->count(); ++i)
            visited << history->get(i);
        const PaneroCopyPopup::Answer answer =
            PaneroCopyPopup::ask(krMainWindow, fileNames, virtualDestination ? int(fileNames.size()) : folders, move,
                                 onePanel ? QUrl() : panel->otherPanel()->virtualPath(), panel->virtualPath(), visited);
        if (answer.destination.isEmpty())
            return; // cancelled
        destination = answer.destination;
        enqueue = answer.later;
        newFolder = answer.newFolder;
    } else {
        destination = FileSystem::ensureTrailingSlash(panel->otherPanel()->virtualPath());
    }

    // one file into a folder: the full path with its name (the job refreshes the folder
    // the path names; a path without the trailing slash is already a new name)
    if (fileNames.count() == 1 && destination.path().endsWith(QLatin1Char('/')) && destination.scheme() != QLatin1String("virt")) {
        FileItem *item = files()->getFileItem(fileNames[0]);
        if (item && !item->isDir())
            destination.setPath(destination.path() + item->getUrl().fileName());
    }

    const JobMan::StartMode startMode =
        enqueue && krJobMan->isQueueModeEnabled() ? JobMan::Delay :
        !enqueue && !krJobMan->isQueueModeEnabled() ? JobMan::Start : JobMan::Enqueue;

    const QList<QUrl> fileUrls = files()->getUrls(fileNames);

    if (move) {
        // after the delete return the cursor to the first unmarked file above the current item
        panel->prepareToDelete();
    }

    // make sure the user does not overwrite multiple files by mistake
    if (fileNames.count() > 1) {
        destination = FileSystem::ensureTrailingSlash(destination);
    }

    const KIO::CopyJob::CopyMode mode = move ? KIO::CopyJob::Move : KIO::CopyJob::Copy;
    if (newFolder.isEmpty()) {
        FileSystemProvider::instance().startCopyFiles(fileUrls, destination, mode, true, startMode);
    } else { // the pop-up said "will be made": first the folder, then the copy (review 1-6)
        PaneroNewFolder::ensure(newFolder, krMainWindow, [fileUrls, destination, mode, startMode](const QList<QUrl> &made) {
            FileSystemProvider::instance().startCopyFiles(fileUrls, destination, mode, true, startMode, made);
        });
    }

    // the copied/moved files are unmarked once the job is started (Total Commander, D-022);
    // a cancelled dialog returned above and kept them
    unselectAfterOperation();
}

void ListPanelFunc::unselectAfterOperation(KrPanel *source)
{
    KrPanel *p = source ? source : panel;
    if (!p || !p->view
        || !KConfigGroup(krConfig, "Look&Feel").readEntry("UnselectBeforeOperation", _UnselectBeforeOperation))
        return;
    if (p->view->numSelected() == 0)
        return;
    p->view->saveSelection(); // Edit > Restore Selection brings them back
    p->view->unselectAll();
}

// called from SLOTS to begin the renaming process
void ListPanelFunc::rename()
{
    panel->searchBar->hideBarIfSearching();
    panel->view->renameCurrentItem();
}

// called by signal itemRenamed() from the view to complete the renaming process
void ListPanelFunc::rename(const QString &oldname, const QString &newname)
{
    if (oldname == newname)
        return ; // do nothing

    if (newname.isEmpty()) {
        // show a message to avoid that e.g. the user be fast-typing and think that everything went all right
        PaneroMessage::error(krMainWindow, i18n("The renaming of \"%1\" has not been performed because the proposed name was empty.", oldname));
        // return the focus to the panel
        panel->view->widget()->setFocus();
        // do not continue the renaming process
        return;
    }

    // set current after rename
    panel->view->setNameToMakeCurrent(newname);

    // as always - the filesystem do the job
    files()->rename(oldname, newname);
}

void ListPanelFunc::mkdir()
{
    // Panero (D-059 P1): a pop-up; the name is checked as it is typed ("a/b" makes both)
    PaneroFieldPopup ask(krMainWindow, i18n("New folder"), i18n("In “%1”", placeName(files()->currentDirectory())),
                         QIcon::fromTheme(QStringLiteral("folder-new")));
    ask.setObjectName(QStringLiteral("paneroNewFolder"));
    ask.field()->setPlaceholderText(i18n("Folder name"));
    ask.setVerb(i18n("Create"), QIcon::fromTheme(QStringLiteral("folder-new")));
    ask.setCheck([this](const QString &text) {
        const QString first = text.trimmed().section(QLatin1Char('/'), 0, 0);
        if (text.trimmed().startsWith(QLatin1Char('/')))
            return QString();
        if (text.contains(QLatin1Char('/'))) // nested folders: only the parts must be names
            return first.isEmpty() ? QString() : PaneroPopupParts::nameProblem(first, false, true);
        return PaneroPopupParts::nameProblem(text, files()->getFileItem(text.trimmed()) != nullptr, true);
    });
    bool ok = false;
    const QString dirName = ask.ask(&ok).trimmed();
    if (!ok || dirName.isEmpty())
        return;

    const QString firstName = dirName.section('/', 0, 0, QString::SectionIncludeLeadingSep);
    // if the user canceled or the name was composed of slashes -> quit
    if (!dirName.startsWith('/') && firstName.isEmpty()) {
        return;
    }

    // notify the user about an existing folder if only a single directory was given
    if (!dirName.contains('/') && files()->getFileItem(firstName)) {
        // focus the existing directory
        panel->view->setCurrentItem(firstName);
        // show an error message
        PaneroMessage::error(krMainWindow, i18n("A folder or a file with this name already exists."));
        return;
    }

    // focus new directory when next refresh happens
    panel->view->setNameToMakeCurrent(firstName);

    // create new directory (along with underlying directories if necessary)
    files()->mkDir(dirName);

    // Panero: keyboard back in the panel (also when F7 was clicked on the function key
    // bar), so Enter opens the new folder the cursor is on
    panel->gui->slotFocusOnMe();
    if (panel->view->widget())
        panel->view->widget()->setFocus(Qt::OtherFocusReason);
}

void ListPanelFunc::defaultOrAlternativeDeleteFiles(bool invert)
{
    const bool trash = KConfigGroup(krConfig, "General").readEntry("Move To Trash", _MoveToTrash);
    deleteFiles(trash != invert);
}

void ListPanelFunc::deleteFiles(bool moveToTrash)
{
    panel->searchBar->hideBarIfSearching();

    const bool isVFS = files()->type() == FileSystem::FS_VIRTUAL;
    if (isVFS && files()->isRoot()) {
        // only virtual deletion possible
        removeVirtualFiles();
        return;
    }

    // first get the selected file names list
    const QStringList fileNames = markedNames();
    if (fileNames.isEmpty())
        return;

    // move to trash: only if possible
    // Panero: where the Trash is not available (servers, archives) the user is always told that
    // the files are deleted permanently, whatever the confirmation settings (RL-1, D-045 B16)
    const bool trashUnavailable = moveToTrash && !files()->canMoveToTrash(fileNames);
    moveToTrash = moveToTrash && !trashUnavailable;

    // now ask the user if he/she is sure:

    QSet<QString> folders; // their icon in the question (from the listing: nothing is read)
    for (const QString &name : fileNames) {
        FileItem *item = files()->getFileItem(name);
        if (item && item->isDir())
            folders.insert(name);
    }
    const QList<QUrl> confirmedUrls = confirmDeletion(
        files()->getUrls(fileNames), moveToTrash, isVFS, false, trashUnavailable, folders);

    if (confirmedUrls.isEmpty())
        return; // nothing to delete

    // folders get the folder icon in the Activity's history
    QList<QUrl> folderUrls;
    for (const QString &name : qAsConst(folders))
        folderUrls << files()->getUrl(name);
    PaneroActivity::self()->noteFolders(folderUrls);

    // after the delete return the cursor to the first unmarked
    // file above the current item;
    panel->prepareToDelete();

    // let the filesystem do the job...
    files()->deleteFiles(confirmedUrls, moveToTrash);
}

/// The cloud drive ("OneDrive") one of @p urls is on, or its offline copy (synchronised
/// both ways); empty elsewhere. Deleting there always asks (D-048).
static QString cloudDriveOf(const QList<QUrl> &urls)
{
#ifndef Q_OS_WIN
    for (const QUrl &url : urls) {
        if (!url.isLocalFile())
            continue;
        QString remote, relative;
        if (PaneroOffline::instance()->cloudPath(url.toLocalFile(), &remote, &relative)) {
            const QString label = PaneroCloud::instance()->entry(QStringLiteral("rclone:") + remote).label;
            return label.isEmpty() ? remote : label;
        }
    }
#else
    Q_UNUSED(urls)
#endif
    return QString();
}

/// True when @p urls are not all in one folder (search results): what is marked may be more
/// than what is seen, so moving them to the Trash asks (D-070 Q3).
static bool inSeveralFolders(const QList<QUrl> &urls)
{
    auto folder = [](const QUrl &url) { return url.adjusted(QUrl::StripTrailingSlash).adjusted(QUrl::RemoveFilename); };
    return std::any_of(urls.cbegin(), urls.cend(), [&](const QUrl &url) { return folder(url) != folder(urls.first()); });
}

bool ListPanelFunc::confirmImageDeletion(QWidget *parent, const QString &path, bool moveToTrash)
{
    return confirmImageDeletion(parent, QStringList{path}, moveToTrash);
}

bool ListPanelFunc::confirmImageDeletion(QWidget *parent, const QStringList &paths, bool moveToTrash)
{
    QStringList names;
    QList<QUrl> urls;
    for (const QString &path : paths) {
        names.append(QFileInfo(path).fileName());
        urls.append(QUrl::fromLocalFile(path));
    }
    const QString cloud = cloudDriveOf(urls);
    if (moveToTrash) {
        // Panero: Ctrl+Z restores a trashed photo; the question is off by default (D-045 B15),
        // always on cloud drives (D-048)
        const bool folders = inSeveralFolders(urls);
        if (folders)
            std::transform(paths.cbegin(), paths.cend(), names.begin(), [](const QString &path) { return KShell::tildeCollapse(path); });
        return (cloud.isEmpty() && !folders && !KConfigGroup(krConfig, "Advanced").readEntry("Confirm Trash", _ConfirmTrash))
            || PaneroDeleteQuestion::ask(parent, folders ? PaneroDeleteQuestion::TrashFromFolders : PaneroDeleteQuestion::Trash, names, {}, cloud);
    }
    // The viewer never falls back to permanent deletion without an explicit confirmation.
    return PaneroDeleteQuestion::ask(parent, PaneroDeleteQuestion::NoTrash, names, {}, cloud);
}

QList<QUrl> ListPanelFunc::confirmDeletion(const QList<QUrl> &urls, bool moveToTrash,
                                           bool virtualFS, bool showPath, bool trashUnavailable,
                                           const QSet<QString> &folders)
{
    const bool severalFolders = moveToTrash && inSeveralFolders(urls);
    QStringList files;
    for (const QUrl& fileUrl : urls) {
        files.append(showPath || severalFolders ? KShell::tildeCollapse(fileUrl.toDisplayString(QUrl::PreferLocalFile)) : fileUrl.fileName());
    }

    const KConfigGroup advancedGroup(krConfig, "Advanced");
    // Panero (D-045 B15, B16): moving to the Trash can be undone and asks only when "Confirm Trash"
    // is on; permanent deletion says that it is permanent; where the Trash was asked for but is not
    // available, the question always comes; on cloud drives it always comes too (D-048)
    const QString cloud = cloudDriveOf(urls);
    const bool ask = !cloud.isEmpty() || severalFolders
        || (moveToTrash ? advancedGroup.readEntry("Confirm Trash", _ConfirmTrash)
                        : (trashUnavailable || advancedGroup.readEntry("Confirm Delete", _ConfirmDelete)));
    if (ask) {
        // Panero (D-047): one movable question in Panero's look for all cases
        const PaneroDeleteQuestion::Kind kind = severalFolders ? PaneroDeleteQuestion::TrashFromFolders
                                                : moveToTrash ? PaneroDeleteQuestion::Trash
                                                : trashUnavailable ? PaneroDeleteQuestion::NoTrash
                                                : virtualFS ? PaneroDeleteQuestion::SearchResults
                                                            : PaneroDeleteQuestion::Permanent;
        const bool confirmed = PaneroDeleteQuestion::ask(krMainWindow, kind, files, folders, cloud);
        if (!confirmed) {
            return QList<QUrl>();
        }
    }

    // we want to warn the user about non-empty dir
    // Panero: only for permanent deletion; a trashed folder comes back with Undo (D-045 B15).
    // One question for all such folders, in the same look (D-048 D3).
    const bool emptyDirVerify = !moveToTrash && advancedGroup.readEntry("Confirm Unempty Dir", _ConfirmUnemptyDir);
    if (!emptyDirVerify)
        return urls;

    // NOTE: we only support verifying local files for this safeguard option
    QList<QUrl> nonEmpty;
    QStringList nonEmptyNames;
    for (const QUrl &url : urls) {
        if (!url.isLocalFile())
            continue;
        const QString filePath = url.toLocalFile();
        const QFileInfo fileInfo(filePath);
        if (fileInfo.isDir() && !fileInfo.isSymLink()
            && !QDir(filePath).entryList(QDir::AllEntries | QDir::System | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty()) {
            nonEmpty << url;
            nonEmptyNames << (showPath ? filePath : url.fileName());
        }
    }
    if (nonEmpty.isEmpty())
        return urls;
    switch (PaneroDeleteQuestion::askNonEmptyFolders(krMainWindow, nonEmptyNames, nonEmpty.size() < urls.size())) {
    case PaneroDeleteQuestion::Confirm:
        return urls;
    case PaneroDeleteQuestion::Skip: {
        QList<QUrl> rest = urls;
        for (const QUrl &url : qAsConst(nonEmpty))
            rest.removeAll(url);
        return rest;
    }
    case PaneroDeleteQuestion::Cancel:
        break;
    }
    return QList<QUrl>();
}

void ListPanelFunc::removeVirtualFiles()
{
    if (files()->type() != FileSystem::FS_VIRTUAL) {
        qWarning() << "filesystem not virtual";
        return;
    }

    const QStringList fileNames = panel->getSelectedNames();
    if (fileNames.isEmpty())
        return;

    const QString text =
        i18np("Remove this item from the list? The file itself stays where it is.",
              "Remove these %1 items from the list? The files themselves stay where they are.", fileNames.count());
    if (PaneroMessage::warningContinueCancelList(krMainWindow, text, fileNames, i18n("Remove from the List"),
                                               KStandardGuiItem::remove()) != KMessageBox::Continue)
        return;

    auto *fileSystem = dynamic_cast<VirtualFileSystem*>(files());
    fileSystem->remove(fileNames);
}

void ListPanelFunc::goInside(const QString& name)
{
    openFileNameInternal(name, false);
}

void ListPanelFunc::runCommand(const QString& cmd)
{
    qDebug() << "command=" << cmd;
    const QString workdir = panel->virtualPath().isLocalFile() ?
            panel->virtualPath().path() : QDir::homePath();

    /* A note from kjob.h (KIO::CommandLauncherJob is a KJob):
     *
     * KJob and its subclasses are meant to be used
     * in a fire-and-forget way. Jobs will delete themselves
     * when they finish using deleteLater() (although this
     * behaviour can be changed), so a job instance will
     * disappear after the next event loop run.
     */
    auto *job = new KIO::CommandLauncherJob(cmd, this);
    job->setUiDelegate(new KDialogJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, krMainWindow));
    job->setWorkingDirectory(workdir);
    job->start();
}

void ListPanelFunc::runService(const KService &service, const QList<QUrl>& urls)
{
    qDebug() << "service name=" << service.name();
    KIO::DesktopExecParser parser(service, urls);
    QStringList args = parser.resultingArguments();
    if (!args.isEmpty()) {
        runCommand(KShell::joinArgs(args));
        // opened: the marks are cleared (Total Commander, D-022)
        unselectAfterOperation();
    } else
        PaneroMessage::error(nullptr, i18n("%1 cannot open %2", service.name(), KrServices::toStringList(urls).join(", ")));
}

void ListPanelFunc::displayOpenWithDialog(const QList<QUrl>& urls)
{
    if (PaneroWinOpen::openWith(urls, krMainWindow))
        return;
    // NOTE: we are not using KRun::displayOpenWithDialog() because we want the commands working
    // directory to be the panel directory
    KOpenWithDialog dialog(urls, panel);
    dialog.hideRunInTerminal();
    if (dialog.exec()) {
        KService::Ptr service = dialog.service();
        if(!service)
            service = KService::Ptr(new KService(dialog.text(), dialog.text(), QString()));
        runService(*service, urls);
    }
}

QUrl ListPanelFunc::browsableArchivePath(const QString &filename)
{
    FileItem *fileitem = files()->getFileItem(filename);
    QUrl url = files()->getUrl(filename);
    QString mime = fileitem->getMime();

    if(url.isLocalFile()) {
        QString protocol = krArcMan.registeredProtocol(mime);
        if(!protocol.isEmpty()) {
            url.setScheme(protocol);
            return url;
        }
    }
    return QUrl();
}

// this is done when you double click on a file
void ListPanelFunc::execute(const QString& name)
{
    // Panero (FM-4): a file opened from the panel is one of the sidebar's Recent
    if (FileItem *item = files()->getFileItem(name)) {
        if (!item->isDir() && item->getUrl().isLocalFile())
            PaneroRecent::self()->noteFile(item->getUrl());
    }
    if (!openImageViewer(name))
        openFileNameInternal(name, true);
}

void ListPanelFunc::typeAction(const QString &id, const QStringList &names, const QString &position)
{
    if (id == QLatin1String("combine-pdf")) {
        // Combine into One PDF… (FM-1, DOC-3): the PDFs in the panel's order; the tool asks where
        QStringList urls;
        for (const QString &name : names) {
            const QUrl url = files()->getUrl(name);
            if (url.isLocalFile() && PaneroTypeActions::typeOfName(name, false) == PaneroTypeActions::Type::Pdf)
                urls << url.toString();
        }
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: type action %s on %d files", qPrintable(id), int(urls.size()));
        if (urls.size() > 1 && !PaneroTools::self()->open(QStringLiteral("pdf"), urls, QStringLiteral("combine"), QString()))
            PaneroMessage::error(krMainWindow, PaneroTools::self()->lastError());
        return;
    }
    if (id == QLatin1String("send-mail")) {
        // Send by E-mail… (FM-10): any local files, from the type's section or Quick View
        QStringList paths;
        for (const QString &name : names) {
            const QUrl url = files()->getUrl(name);
            if (url.isLocalFile())
                paths << url.toLocalFile();
        }
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: type action %s on %d files", qPrintable(id), int(paths.size()));
        if (!paths.isEmpty())
            PaneroSendMail::send(krMainWindow, paths);
        return;
    }
    if (id == QLatin1String("extract-here") || id == QLatin1String("extract-to")) {
        // the Archive row (FM-1): Krusader's unpack, here or to a folder that is asked for
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: type action %s on %d files", qPrintable(id), int(names.size()));
        if (id == QLatin1String("extract-here"))
            unpackHere(names);
        else
            unpackTo(names);
        return;
    }
    if (id == QLatin1String("extract-pdf")) {
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: type action %s on %d files", qPrintable(id), int(names.size()));
        // Extract Pages… (FM-1): the PDF in Pages, where the pages are chosen
        if (names.size() == 1)
            openPdf(names.first(), QStringLiteral("pages"));
        return;
    }
    if (id == QLatin1String("open-pdf") || id == QLatin1String("print-pdf")) {
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: type action %s on %d files", qPrintable(id), int(names.size()));
        // Print…: each PDF in its window, in Print mode (the PDF itself goes to the printer)
        const QString where = id == QLatin1String("print-pdf") ? QStringLiteral("print") : position;
        for (const QString &name : names)
            openPdf(name, where);
        return;
    }
    if (id == QLatin1String("trim-video")) {
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: type action %s on %d files", qPrintable(id), int(names.size()));
        // Trim… (MED-3): the video opens in the Player's Trim
        if (names.size() == 1)
            openPlayer(names.first(), QStringLiteral("trim"));
        return;
    }
    if (id == QLatin1String("open-text")) {
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: type action %s on %d files", qPrintable(id), int(names.size()));
        // one window, each file a tab; Quick View passes the line it showed
        for (const QString &name : names)
            openText(files()->getUrl(name), names.size() == 1 ? position : QString());
        return;
    }
    if (id == QLatin1String("open-player")) {
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: type action %s on %d files", qPrintable(id), int(names.size()));
        // one window (Phase 27): the first file plays; Quick View passes where it was
        for (const QString &name : names)
            if (openPlayer(name, position))
                break;
        return;
    }
    QStringList photos;
    QString first;
    for (const QString &name : names) {
        const QUrl url = files()->getUrl(name);
        if (url.isLocalFile() && PaneroImageViewer::supportsPath(url.toLocalFile())) {
            photos << url.toLocalFile();
            if (first.isEmpty())
                first = name;
        }
    }
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: type action %s on %d files", qPrintable(id), int(names.size()));
    if (photos.isEmpty())
        return;
    if (id == QLatin1String("open-photos"))
        openImageViewer(first);
    // D-053: Print and Photo Sheet start with the marked photos (or this one), in the panel's order.
    else if (id == QLatin1String("print"))
        openImageViewer(first, ViewerStart::Print);
    else if (id == QLatin1String("photo-sheet"))
        openImageViewer(first, ViewerStart::Sheet);
    else if (id == QLatin1String("create-pdf"))
        openImageViewer(first, ViewerStart::Pdf);
    else if (id == QLatin1String("edit-photo"))
        openImageViewer(first, ViewerStart::Edit);
    else if (id == QLatin1String("slideshow"))
        openImageViewer(first, ViewerStart::Slideshow);
    else if (id == QLatin1String("rotate-left") || id == QLatin1String("rotate-right"))
        PaneroPhotoRotation::rotate(photos, id == QLatin1String("rotate-right") ? 1 : -1, krMainWindow);
}

bool ListPanelFunc::openPdf(const QString &name, const QString &position)
{
    const FileItem *item = files()->getFileItem(name);
    if (!item || item->isDir() || !item->isReadable())
        return false;
    const QUrl url = files()->getUrl(name);
    if (!url.isLocalFile() || PaneroTypeActions::typeOfName(name, false) != PaneroTypeActions::Type::Pdf
        || !PaneroTools::self()->available().contains(QStringLiteral("pdf")))
        return false;
    if (!PaneroTools::self()->open(QStringLiteral("pdf"), {url.toString()}, position, QString())) {
        PaneroMessage::error(krMainWindow, PaneroTools::self()->lastError());
        return true;
    }
    return true;
}

bool ListPanelFunc::openPlayer(const QString &name, const QString &position)
{
    const FileItem *item = files()->getFileItem(name);
    if (!item || item->isDir() || !item->isReadable())
        return false;
    const QUrl url = files()->getUrl(name);
    const auto type = PaneroTypeActions::typeOfName(name, false);
    if (!url.isLocalFile() || (type != PaneroTypeActions::Type::Video && type != PaneroTypeActions::Type::Audio)
        || !PaneroTools::self()->available().contains(QStringLiteral("player")))
        return false;
    if (!PaneroTools::self()->open(QStringLiteral("player"), {url.toString()}, position, QString()))
        PaneroMessage::error(krMainWindow, PaneroTools::self()->lastError());
    return true;
}

bool ListPanelFunc::openText(const QUrl &url, const QString &position)
{
    if (!url.isLocalFile() || !PaneroTools::self()->available().contains(QStringLiteral("text")))
        return false;
    const QString path = url.toLocalFile();
    using Type = PaneroTypeActions::Type;
    bool text = PaneroTypeActions::typeOfName(path, false) == Type::Text;
    if (!text && !PaneroSlowPaths::isSlowPath(path)) {
        // no telling extension (README, .bashrc, a new empty file): the content
        // decides, on local disks only (a few bytes are read)
        const QFileInfo info(path);
        text = info.isFile() && (info.size() == 0 || PaneroTypeActions::typeOf(QMimeDatabase().mimeTypeForFile(info).name(), false) == Type::Text);
    }
    if (!text)
        return false;
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: open text %s at=%s", qPrintable(url.fileName()), qPrintable(position.isEmpty() ? QStringLiteral("-") : position));
    if (!PaneroTools::self()->open(QStringLiteral("text"), {url.toString()}, position, QString()))
        PaneroMessage::error(krMainWindow, PaneroTools::self()->lastError());
    return true;
}

bool ListPanelFunc::openImageViewer(const QString &name, ViewerStart mode)
{
    const FileItem *item = files()->getFileItem(name);
    if (!item || item->isDir() || !item->isReadable())
        return false;

    const QUrl url = files()->getUrl(name);
    if (!url.isLocalFile() || !PaneroImageViewer::supportsPath(url.toLocalFile()))
        return false;

    // Snapshot the view's sort and filter order, without opening any files;
    // the videos too when Panero Player is installed (PH-1).
    const bool videos = PaneroImageViewer::showsVideos();
    QStringList images;
    for (KrViewItem *entry = panel->view->getFirst(); entry; entry = panel->view->getNext(entry)) {
        const auto *file = files()->getFileItem(entry->name());
        if (!file || file->isDir())
            continue;
        const QUrl candidate = files()->getUrl(entry->name());
        if (candidate.isLocalFile() && PaneroImageViewer::showsPath(candidate.toLocalFile(), videos))
            images.append(candidate.toLocalFile());
    }
    const int start = images.indexOf(url.toLocalFile());
    if (start < 0)
        return false;

    // Panero: marks, deletion and returning to this panel (D-023, H9).
    PaneroViewerController *viewer = PaneroViewerController::open(images, start, panel);
    if (mode == ViewerStart::Edit)
        viewer->window()->beginEditWhenReady();
    else if (mode == ViewerStart::Slideshow)
        viewer->window()->startSlideshow(); // PH-6: the marked photos, or all from this one
    else if (mode != ViewerStart::View)
        viewer->window()->beginPrint(mode == ViewerStart::Sheet, false, mode == ViewerStart::Pdf);
    return true;
}

void ListPanelFunc::pack()
{
    // Panero (D-024): one-panel mode packs next to the files (the other panel is hidden)
    const bool onePanel = MAIN_VIEW && MAIN_VIEW->isOnePanel();
    packTo(onePanel ? panel->virtualPath() : panel->otherPanel()->virtualPath());
}

void ListPanelFunc::packHere()
{
    packTo(panel->virtualPath());
}

bool ListPanelFunc::archiveSource(const QStringList &names, QUrl *folder, QStringList *below)
{
    *folder = files()->currentDirectory();
    *below = names;
    if (files()->type() != FileSystem::FS_VIRTUAL)
        return true;
    // the results' own address (virt:/) is no place a packer can work in (review 1-13)
    const QList<QUrl> urls = files()->getUrls(names);
    const auto parentOf = [](const QUrl &url) { return url.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash); };
    QUrl base = urls.isEmpty() ? QUrl() : parentOf(urls.first());
    bool found = !base.isEmpty() && base.scheme() != QLatin1String("virt");
    for (int i = 1; found && i < urls.size(); ++i) {
        const QUrl parent = parentOf(urls.at(i));
        while (found && base != parent && !base.isParentOf(parent)) {
            const QUrl up = KIO::upUrl(base).adjusted(QUrl::StripTrailingSlash);
            // (files on a server are fetched into one folder: they must come from one)
            found = base.isLocalFile() && up != base;
            base = up;
        }
    }
    if (!found) {
        PaneroMessage::information(krMainWindow, i18n("These files are not in one place. Copy them into one folder first."));
        return false;
    }
    *folder = base;
    below->clear();
    const QString start = base.path().endsWith(QLatin1Char('/')) ? base.path() : base.path() + QLatin1Char('/');
    for (const QUrl &url : urls)
        below->append(url.path().mid(start.size()));
    return true;
}

void ListPanelFunc::packTo(const QUrl &suggestedFolder)
{
    const QStringList marked = panel->getSelectedNames();
    QStringList fileNames;
    QUrl source;
    if (marked.isEmpty() || !archiveSource(marked, &source, &fileNames))
        return;

    // choose the default name
    QString defaultName = panel->virtualPath().fileName();
    if (defaultName.isEmpty())
        defaultName = "pack";
    if (fileNames.count() == 1) {
        defaultName = fileNames.first().section(QLatin1Char('/'), -1);
        // one file: its name without the extension ("notes.txt" -> notes.zip)
        const FileItem *item = files()->getFileItem(marked.first());
        const int dot = defaultName.lastIndexOf(QLatin1Char('.'));
        if (item && !item->isDir() && dot > 0)
            defaultName = defaultName.left(dot);
    }
    // Panero (D-059 P5): name, kind and folder in a pop-up; an archive that is there is
    // named in it (no second question)
    const PaneroCompressPopup::Answer answer =
        PaneroCompressPopup::ask(krMainWindow, fileNames, defaultName, suggestedFolder.scheme() == QLatin1String("virt") ? source : suggestedFolder, source);
    if (answer.archive.isEmpty())
        return; // cancelled
    const QUrl destURL = answer.archive;
    const QUrl destFolder = destURL.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
    const bool packToOtherPanel = destFolder.matches(panel->otherPanel()->virtualPath(), QUrl::StripTrailingSlash);
    // folders without a watcher (cloud drives, D-018) show the new archive after a refresh
    const bool packHere = destFolder.matches(panel->virtualPath(), QUrl::StripTrailingSlash);

    PackJob * job = PackJob::createPacker(source, destURL, fileNames, answer.type, answer.options);
    job->setUiDelegate(KIO::createDefaultJobUiDelegate());
    job->uiDelegate()->setAutoErrorHandlingEnabled(true);
    // Panero: progress window and jobs button like the other file operations (D-022)
    krJobMan->manageStartedJob(KrJob::createStartedJob(KrJob::Pack, files()->getUrls(marked), destURL,
                                                       i18n("Compress to %1", destURL.toDisplayString(QUrl::PreferLocalFile)), job),
                               job);

    if (packToOtherPanel)
        connect(job, &PackJob::result, panel->otherPanel()->func, &ListPanelFunc::refresh);
    if (packHere)
        connect(job, &PackJob::result, this, &ListPanelFunc::refresh);

    // the packed files are unmarked (Total Commander, D-022)
    unselectAfterOperation();

}

bool ListPanelFunc::folderAmong(const QStringList &fileNames)
{
    for (const QString &name : fileNames) {
        const FileItem *item = files()->getFileItem(name);
        if (item && item->isDir()) {
            PaneroMessage::information(krMainWindow, i18n("“%1” is a folder, not an archive. Mark one or more archives (zip, 7z, tar …) first.", name));
            return true;
        }
    }
    return false;
}

void ListPanelFunc::testArchive()
{
    const QStringList marked = panel->getSelectedNames();
    QStringList fileNames;
    QUrl source;
    if (marked.isEmpty() || folderAmong(marked) || !archiveSource(marked, &source, &fileNames))
        return;

    TestArchiveJob * job = TestArchiveJob::testArchives(source, fileNames);
    job->setUiDelegate(KIO::createDefaultJobUiDelegate());
    job->uiDelegate()->setAutoErrorHandlingEnabled(true);
    krJobMan->manageStartedJob(KrJob::createStartedJob(KrJob::Test, files()->getUrls(marked), QUrl(),
                                                       i18n("Test archives"), job),
                               job);
}

void ListPanelFunc::unpack()
{
    unpackTo(panel->getSelectedNames());
}

void ListPanelFunc::unpackTo(const QStringList &marked)
{
    QStringList fileNames;
    QUrl source;
    if (marked.isEmpty() || folderAmong(marked) || !archiveSource(marked, &source, &fileNames))
        return;

    const QString heading = fileNames.count() == 1 ? i18n("Extract “%1”", fileNames.first().section(QLatin1Char('/'), -1))
                                                   : i18np("Extract %1 archive", "Extract %1 archives", fileNames.count());

    // Panero (D-059 P5): the folder pop-up; one-panel mode suggests this folder (D-024)
    const bool onePanel = MAIN_VIEW && MAIN_VIEW->isOnePanel();
    QList<QUrl> visited;
    if (onePanel)
        visited << panel->otherPanel()->virtualPath();
    for (int i = 0; i < history->count(); ++i)
        visited << history->get(i);
    QUrl dest = PaneroCopyPopup::askFolder(krMainWindow, heading, i18n("Extract"), QIcon::fromTheme(QStringLiteral("archive-extract")),
                                           QStringLiteral("extract"), onePanel ? source : panel->otherPanel()->virtualPath(), source, visited);
    if (dest.isEmpty()) return ;   // the user canceled

    bool packToOtherPanel = (dest.matches(panel->otherPanel()->virtualPath(), QUrl::StripTrailingSlash));

    UnpackJob * job = UnpackJob::createUnpacker(source, dest, fileNames);
    job->setUiDelegate(KIO::createDefaultJobUiDelegate());
    job->uiDelegate()->setAutoErrorHandlingEnabled(true);
    krJobMan->manageStartedJob(KrJob::createStartedJob(KrJob::Unpack, files()->getUrls(marked), dest,
                                                       i18n("Extract to %1", dest.toDisplayString(QUrl::PreferLocalFile)), job),
                               job);

    if (packToOtherPanel)
        connect(job, &UnpackJob::result, panel->otherPanel()->func, &ListPanelFunc::refresh);

}

void ListPanelFunc::unpackHere()
{
    unpackHere(panel->getSelectedNames());
}

namespace
{
/// The folder an archive is extracted into: its name without the archive's extension
/// ("Photos 2025.tar.gz" → "Photos 2025")
QString archiveFolderName(const QString &archive)
{
    const QString suffix = KrArcHandler::nameEnding(archive);
    if (!suffix.isEmpty() && archive.size() > suffix.size() + 1 && archive.endsWith(QLatin1Char('.') + suffix, Qt::CaseInsensitive))
        return archive.left(archive.size() - suffix.size() - 1);
    const QString base = QFileInfo(archive).completeBaseName();
    return base.isEmpty() ? archive : base;
}

/// After Extract Here: an archive that held one folder of its own name ("Photos.zip"
/// with "Photos/…") gives "Photos/" (or "Photos (2)/"), not "Photos/Photos/". Local
/// folders only; three renames on the same disk, nothing copied.
void flattenSingleFolder(const QString &folder, const QString &archiveName)
{
    if (PaneroSlowPaths::isSlowPath(folder))
        return; // a cloud or network folder: each look is a request (D-018)
    const QDir dir(folder);
    const QFileInfoList entries = dir.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    if (entries.size() != 1 || !entries.first().isDir() || entries.first().isSymLink() || entries.first().fileName() != archiveName)
        return;
    QString aside = folder + QStringLiteral(".panero-extract");
    for (int n = 2; QFileInfo::exists(aside); ++n)
        aside = folder + QStringLiteral(".panero-extract-%1").arg(n);
    QDir parent = QFileInfo(folder).dir();
    if (!parent.rename(dir.dirName(), QFileInfo(aside).fileName()))
        return;
    if (!QDir().rename(aside + QLatin1Char('/') + archiveName, folder)) {
        parent.rename(QFileInfo(aside).fileName(), dir.dirName()); // as it was
        return;
    }
    QDir().rmdir(aside);
}
}

void ListPanelFunc::unpackHere(const QStringList &fileNames)
{
    if (fileNames.isEmpty() || folderAmong(fileNames))
        return;
    // Panero (owner, 0.11.0~dev.1): each archive into a folder of its own, named like
    // the archive, beside it (also from Find's results)
    const QUrl here = panel->virtualPath();
    const QList<QUrl> archives = files()->getUrls(fileNames);
    QSet<QString> claimed; // two archives named alike ("a.zip", "a.tar.gz"): "a" and "a (2)"
    for (const QUrl &archive : archives) {
        const QUrl parent = archive.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
        const QString base = archiveFolderName(archive.fileName());
        const bool listed = parent.matches(here, QUrl::StripTrailingSlash);
        const bool canLook = parent.isLocalFile() && !PaneroSlowPaths::isSlowPath(parent.toLocalFile());
        // a free name: from the panel's list, or the disk where looking costs nothing
        QString name = base;
        for (int n = 2; n < 1000; ++n) {
            const bool taken = claimed.contains(parent.path() + QLatin1Char('/') + name)
                || (listed ? files()->getFileItem(name) != nullptr : canLook && QFileInfo::exists(QDir(parent.toLocalFile()).filePath(name)));
            if (!taken)
                break;
            name = QStringLiteral("%1 (%2)").arg(base).arg(n);
        }
        claimed << parent.path() + QLatin1Char('/') + name;
        QUrl folder = parent;
        folder.setPath(parent.path() + QLatin1Char('/') + name);
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: extract here %s into %s", qPrintable(archive.fileName()), qPrintable(name));
        KIO::MkdirJob *mkdir = KIO::mkdir(folder);
        KJobWidgets::setWindow(mkdir, krMainWindow);
        connect(mkdir, &KJob::result, this, [this, archive, parent, folder, base](KJob *made) {
            if (made->error()) {
                made->uiDelegate()->showErrorMessage();
                return;
            }
            UnpackJob *job = UnpackJob::createUnpacker(parent, folder, {archive.fileName()});
            job->setUiDelegate(KIO::createDefaultJobUiDelegate());
            job->uiDelegate()->setAutoErrorHandlingEnabled(true);
            krJobMan->manageStartedJob(KrJob::createStartedJob(KrJob::Unpack, {archive}, folder,
                                                               i18n("Extract to %1", folder.toDisplayString(QUrl::PreferLocalFile)), job),
                                       job);
            connect(job, &UnpackJob::result, this, [this, folder, base](KJob *done) {
                if (!done->error() && folder.isLocalFile())
                    flattenSingleFolder(folder.toLocalFile(), base);
                // a failed or cancelled extraction (a damaged archive, a wrong password)
                // leaves no empty folder behind; one with files in it stays
                if (done->error() && folder.isLocalFile())
                    QDir().rmdir(folder.toLocalFile());
                if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                    qInfo("ui: extract here done error=%d", done->error());
                // folders without a watcher (cloud drives, D-018) show the files after a refresh
                refresh();
            });
        });
    }
}

void ListPanelFunc::createChecksum()
{
    if (!panel->func->files()->isLocal())
        return; // only local, non-virtual files are supported

    const KrViewItemList items = panel->view->getSelectedKrViewItems();

    QStringList fileNames;
    for (KrViewItem *item : items) {
        FileItem *file = panel->func->getFileItem(item);
        fileNames.append(file->getUrl().fileName());
    }

    if (fileNames.isEmpty())
        return; // nothing selected and no valid current file

    Checksum::create(panel->virtualPath().toLocalFile(), fileNames);
}

void ListPanelFunc::matchChecksum()
{
    if (!panel->func->files()->isLocal())
        return; // only local, non-virtual files are supported

    FileItem *currentItem = files()->getFileItem(panel->getCurrentName());
    const QString checksumFilePath = currentItem ? currentItem->getUrl().toLocalFile() : QString();

    Checksum::verify(panel->virtualPath().toLocalFile(), checksumFilePath);
}

void ListPanelFunc::calcSpace()
{
    QStringList fileNames;
    panel->view->getSelectedItems(&fileNames);
    if (fileNames.isEmpty()) {
        // current file is ".." dummy file
        panel->view->selectAllIncludingDirs();
        panel->view->getSelectedItems(&fileNames);
        panel->view->unselectAll();
    }

    SizeCalculator *sizeCalculator = createAndConnectSizeCalculator(files()->getUrls(fileNames));

    // Panero (D-059 P5): the count in a pop-up. It can go on in the background: the Size
    // column shows each folder's size as it is counted.
    enum { Done = 1, Stopped, Background };
    QPointer<SizeCalculator> calculator(sizeCalculator);
    const QString heading = fileNames.count() == 1 ? i18n("Size of “%1”", fileNames.first())
                                                   : i18np("Size of %1 item", "Size of %1 items", fileNames.count());
    PaneroPopup popup(krMainWindow, PaneroPopup::Information, heading);
    popup.setObjectName(QStringLiteral("paneroFolderSizes"));
    popup.setBadgeIcon(QIcon::fromTheme(QStringLiteral("accessories-calculator")));
    auto *result = new QLabel(&popup);
    result->setWordWrap(true);
    result->setTextInteractionFlags(Qt::TextSelectableByMouse);
    popup.addContent(result);
    QPushButton *background = popup.addButton(i18n("In the Background"), QIcon(), Background, PaneroPopup::Secondary);
    background->setToolTip(i18n("Keep counting; each folder's size appears in the Size column"));
    QPushButton *stop = popup.addButton(i18n("Stop"), QIcon(), Stopped, PaneroPopup::Cancel);
    QPushButton *ok = popup.addButton(i18n("OK"), QIcon(), Done, PaneroPopup::Primary);
    ok->hide();
    popup.setDefaultResult(Background);

    bool finished = false;
    QString summary;
    auto describe = [&]() {
        if (!calculator)
            return;
        const KIO::filesize_t size = calculator->totalSize();
        QString text = KIO::convertSize(size);
        if (size >= 1024)
            text = i18nc("size (bytes)", "%1 (%2 bytes)", text, QLocale().toString(size));
        summary = i18nc("in N folders and M files", "%1 in %2 and %3", text,
                        i18np("%1 folder", "%1 folders", calculator->totalDirs()), i18np("%1 file", "%1 files", calculator->totalFiles()));
        result->setText(finished ? summary : summary + QLatin1Char('\n') + i18n("Counting…"));
        popup.updateSize();
    };
    QTimer timer;
    connect(&timer, &QTimer::timeout, &popup, describe);
    timer.start(400);
    connect(sizeCalculator, &SizeCalculator::finished, &popup, [&](bool canceled) {
        if (canceled)
            return;
        finished = true;
        timer.stop();
        describe();
        background->hide();
        stop->hide();
        ok->show();
        ok->setDefault(true);
        ok->setFocus();
    });
    describe();
    const int answer = popup.run();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: folder sizes answer=%d finished=%d %s\n", answer, int(finished), qPrintable(summary));
    if (answer == Stopped && !finished && calculator)
        calculator->cancel();
}

void ListPanelFunc::quickCalcSpace()
{
    const QString currentName = panel->getCurrentName();
    if (currentName.isEmpty()) {
        // current file is ".." dummy, do a verbose calcSpace
        calcSpace();
        return;
    }

    if (!_quickSizeCalculator) {
        _quickSizeCalculator = createAndConnectSizeCalculator(QList<QUrl>());
        panel->connectQuickSizeCalculator(_quickSizeCalculator);
    }

    _quickSizeCalculator->add(files()->getUrl(currentName));
}


SizeCalculator *ListPanelFunc::createAndConnectSizeCalculator(const QList<QUrl> &urls)
{
    auto *sizeCalculator = new SizeCalculator(urls);
    connect(sizeCalculator, &SizeCalculator::calculated, this, &ListPanelFunc::slotSizeCalculated);
    connect(sizeCalculator, &SizeCalculator::finished, panel, &ListPanel::slotUpdateTotals);
    connect(this, &ListPanelFunc::destroyed, sizeCalculator, &SizeCalculator::deleteLater);
    return sizeCalculator;
}

void ListPanelFunc::slotSizeCalculated(const QUrl &url, KIO::filesize_t size)
{
    KrViewItem *item = panel->view->findItemByUrl(url);
    if (!item)
        return;

    item->setSize(size);
    item->redraw();
}

void ListPanelFunc::FTPDisconnect()
{
    // you can disconnect only if connected!
    if (files()->isRemote()) {
        panel->_actions->actFTPDisconnect->setEnabled(false);
        panel->view->setNameToMakeCurrent(QString());
        openUrl(QUrl::fromLocalFile(panel->lastLocalPath()));
    }
}

void ListPanelFunc::newFTPconnection()
{
#ifdef Q_OS_WIN
    const QUrl share = PaneroConnectPopup::askShare(krMainWindow);
    if (!share.isEmpty())
        openUrl(share);
    return;
#endif
    QUrl url = PaneroConnectPopup::ask(krMainWindow); // Panero (D-059 P5)
    // if the user canceled - quit
    if (url.isEmpty())
        return;

    panel->_actions->actFTPDisconnect->setEnabled(true);

    qDebug() << "URL=" << url.toDisplayString();

    openUrl(url);
}

void ListPanelFunc::properties()
{
    const QStringList names = panel->getSelectedNames();
    if (names.isEmpty()) {
        return ;  // no names...
    }

    KFileItemList fileItems;

    for (const QString& name : names) {
        FileItem *fileitem = files()->getFileItem(name);
        if (!fileitem) {
            continue;
        }

        fileItems.push_back(KFileItem(fileitem->getEntry(), files()->getUrl(name)));
    }

    if (fileItems.isEmpty())
        return;

    // Panero (D-059 P6): one item in Panero's pop-up; several in KDE's dialog
    if (fileItems.size() == 1) {
        const QString oldName = names.first();
        if (PaneroPropertiesPopup::ask(krMainWindow, fileItems.first(), [this, oldName](const QString &newName) { rename(oldName, newName); }))
            refresh();
        return;
    }
    auto *dialog = new KPropertiesDialog(fileItems, krMainWindow);
    connect(dialog, &KPropertiesDialog::applied, this, &ListPanelFunc::refresh);
    dialog->show();
}

void ListPanelFunc::refreshActions()
{
    panel->updateButtons();

    if(ACTIVE_PANEL != panel)
        return;

    QString protocol = files()->currentDirectory().scheme();
    krRemoteEncoding->setEnabled(protocol == "ftp" || protocol == "sftp" || protocol == "fish" || protocol == "krarc");
    //krMultiRename->setEnabled( fileSystemType == FileSystem::FS_NORMAL );  // batch rename
    //krProperties ->setEnabled( fileSystemType == FileSystem::FS_NORMAL || fileSystemType == FileSystem::FS_FTP ); // file properties

    /*
      krUnpack->setEnabled(true);                            // unpack archive
      krTest->setEnabled(true);                              // test archive
      krSelect->setEnabled(true);                            // select a group by filter
      krSelectAll->setEnabled(true);                         // select all files
      krUnselect->setEnabled(true);                          // unselect by filter
      krUnselectAll->setEnabled( true);                      // remove all selections
      krInvert->setEnabled(true);                            // invert the selection
      krFTPConnect->setEnabled(true);                        // connect to an ftp
      krFTPNew->setEnabled(true);                            // create a new connection
      krAllFiles->setEnabled(true);                          // show all files in list
      krCustomFiles->setEnabled(true);                       // show a custom set of files
      krRoot->setEnabled(true);                              // go all the way up
          krExecFiles->setEnabled(true);                         // show only executables
    */

    panel->_actions->setViewActions[panel->panelType]->setChecked(true);
    panel->_actions->actFTPDisconnect->setEnabled(files()->isRemote()); // allow disconnecting a network session
    panel->_actions->actCreateChecksum->setEnabled(files()->isLocal());
    panel->_actions->actDirUp->setEnabled(!files()->isRoot());
    panel->_actions->actRoot->setEnabled(!panel->virtualPath().matches(QUrl::fromLocalFile(ROOT_DIR),
                                                                       QUrl::StripTrailingSlash));
    panel->_actions->actHome->setEnabled(!atHome());
    panel->_actions->actHistoryBackward->setEnabled(history->canGoBack());
    panel->_actions->actHistoryForward->setEnabled(history->canGoForward());
    panel->view->op()->emitRefreshActions();
}

FileSystem* ListPanelFunc::files()
{
    if (!fileSystemP)
        fileSystemP = FileSystemProvider::instance().getFilesystem(QUrl::fromLocalFile(ROOT_DIR));
    return fileSystemP;
}

QUrl ListPanelFunc::virtualDirectory()
{
    return _isPaused ? history->currentUrl() : files()->currentDirectory();
}

FileItem *ListPanelFunc::getFileItem(const QString &name)
{
    return files()->getFileItem(name);
}

FileItem *ListPanelFunc::getFileItem(KrViewItem *item)
{
    return files()->getFileItem(item->name());
}

void ListPanelFunc::clipboardChanged(QClipboard::Mode mode)
{
    if (mode == QClipboard::Clipboard && this == copyToClipboardOrigin) {
        disconnect(QApplication::clipboard(), nullptr, this, nullptr);
        copyToClipboardOrigin = nullptr;
    }
}

void ListPanelFunc::copyToClipboard(bool move)
{
    const QStringList fileNames = markedNames();
    if (fileNames.isEmpty())
        return ;  // safety

    QList<QUrl> fileUrls = files()->getUrls(fileNames);
    // pasting into sandboxed apps too (the document portal, D-048)
    QMimeData *mimeData = PaneroPortalDrag::createMimeData(fileUrls);
    mimeData->setData("application/x-kde-cutselection", move ? "1" : "0");

    if (copyToClipboardOrigin)
        disconnect(QApplication::clipboard(), nullptr, copyToClipboardOrigin, nullptr);
    copyToClipboardOrigin = this;

    QApplication::clipboard()->setMimeData(mimeData, QClipboard::Clipboard);

    connect(QApplication::clipboard(), &QClipboard::changed, this, &ListPanelFunc::clipboardChanged);
}

void ListPanelFunc::pasteFromClipboard()
{
    QClipboard * cb = QApplication::clipboard();

    ListPanelFunc *origin = nullptr;

    if (copyToClipboardOrigin) {
        disconnect(QApplication::clipboard(), nullptr, copyToClipboardOrigin, nullptr);
        origin = copyToClipboardOrigin;
        copyToClipboardOrigin = nullptr;
    }

    bool move = false;
    const QMimeData *data = cb->mimeData();
    if (data->hasFormat("application/x-kde-cutselection")) {
        QByteArray a = data->data("application/x-kde-cutselection");
        if (!a.isEmpty())
            move = (a.at(0) == '1'); // true if 1
    }

    QList<QUrl> urls = data->urls();
    if (urls.isEmpty())
        return;

    if(origin && KConfigGroup(krConfig, "Look&Feel").readEntry("UnselectBeforeOperation", _UnselectBeforeOperation)) {
        origin->panel->view->saveSelection();
        for(KrViewItem *item = origin->panel->view->getFirst(); item != nullptr; item = origin->panel->view->getNext(item)) {
            if (urls.contains(item->getFileItem()->getUrl()))
                item->setSelected(false);
        }
    }

    files()->addFiles(urls, move ? KIO::CopyJob::Move : KIO::CopyJob::Copy);
}

ListPanelFunc* ListPanelFunc::otherFunc()
{
    return panel->otherPanel()->func;
}

void ListPanelFunc::historyGotoPos(int pos)
{
    const QUrl url = history->gotoPos(pos);
    if (url.isValid())
        openUrl(url, history->currentItem());
}

void ListPanelFunc::historyBackward()
{
    const QUrl url = history->goBack();
    if (url.isValid())
        openUrl(url, history->currentItem());
}

void ListPanelFunc::historyForward()
{
    const QUrl url = history->goForward();
    if (url.isValid())
        openUrl(url, history->currentItem());
}

void ListPanelFunc::dirUp()
{
    // Panero: the top folder of a cloud drive is as far up as browsing it goes
    if (files()->isRoot())
        return;
    openUrl(KIO::upUrl(files()->currentDirectory()), files()->currentDirectory().fileName());
}

void ListPanelFunc::home()
{
    openUrl(QUrl::fromLocalFile(QDir::homePath()));
}

void ListPanelFunc::root()
{
#ifdef Q_OS_WIN
    const QString top = PaneroPaths::mountPoint(panel->virtualPath()); // (empty: a phone)
    openUrl(QUrl::fromLocalFile(top.isEmpty() ? QStringLiteral(ROOT_DIR) : top));
#else
    openUrl(QUrl::fromLocalFile(ROOT_DIR));
#endif
}

void ListPanelFunc::cdToOtherPanel()
{
    openUrl(panel->otherPanel()->virtualPath());
}

void ListPanelFunc::syncOtherPanel()
{
    otherFunc()->openUrl(panel->virtualPath());
}

bool ListPanelFunc::atHome()
{
    return QUrl::fromLocalFile(QDir::homePath()).matches(panel->virtualPath(), QUrl::StripTrailingSlash);
}

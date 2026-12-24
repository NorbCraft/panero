/*
    SPDX-FileCopyrightText: 2000 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2000 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/


#ifndef PANELFUNC_H
#define PANELFUNC_H

// QtCore
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QUrl>
// QtGui
#include <QClipboard>

#include <KCoreAddons/KJob>
#include <KIO/Global>
#include <KService/KService>

class DirHistoryQueue;
class FileItem;
class FileSystem;
class KrPanel;
class KrViewItem;
class ListPanel;
class SizeCalculator;

class ListPanelFunc : public QObject
{
    friend class ListPanel;
    Q_OBJECT
public slots:
    void execute(const QString&);
    void goInside(const QString&);
    void openUrl(const QUrl &path, const QString& nameToMakeCurrent = QString(),
                 bool manuallyEntered = false);
    /// openUrl() for this panel only, also while the other one browses along.
    void openAlone(const QUrl &url);
    void rename(const QString &oldname, const QString &newname);

    // actions
    void historyBackward();
    void historyForward();
    void dirUp();
    void refresh();
    /// Reload asked for by the user (Ctrl+R, toolbar): on a cloud drive the
    /// drive's folder cache is dropped first, so remote changes appear.
    void reloadByUser();
    void home();
    void root();
    void cdToOtherPanel();
    void FTPDisconnect();
    void newFTPconnection();
    void terminal();
    void view();
    void viewDlg();
    void editFile(const QUrl &filePath = QUrl());
    /** Ask for a filename; if it doesn't exist, create it; edit it */
    void askEditFile();
    void moveFilesDelayed() { moveFiles(true); }
    void copyFilesDelayed() { copyFiles(true); }
    void moveFiles(bool enqueue = false) { copyFiles(enqueue, true); }
    void copyFiles(bool enqueue = false, bool move = false);

    /*!
     * asks the user the new directory name
     */
    void mkdir();
    /** Delete or move selected files to trash - depending on user setting. */
    void defaultDeleteFiles() { defaultOrAlternativeDeleteFiles(false); }
    /** Delete or move selected files to trash - inverting the user setting. */
    void alternativeDeleteFiles() { defaultOrAlternativeDeleteFiles(true); }
    /** Delete virtual files or directories in virtual filesystem. */
    void removeVirtualFiles();
    void rename();
    void krlink(bool sym = true);
    /// Panero: File > Links > New Hardlink (D-024)
    void krlinkHard() { krlink(false); }
    void redirectLink();
    void createChecksum();
    void matchChecksum();
    void pack();
    void unpack();
    /// Panero (D-024, right-click menu): Compress... suggests the panel's own folder
    void packHere();
    /// Panero (D-024, right-click menu): Extract Here - unpack into the panel's folder
    void unpackHere();
    /// Panero (FM-1): Extract To… for these files of the panel (Quick View's footer)
    void unpackTo(const QStringList &marked);
    /// Panero (FM-1): Extract Here for these files of the panel
    void unpackHere(const QStringList &fileNames);
    void testArchive();
    /// Says so and returns true when a folder is among @p fileNames that are to be archives.
    bool folderAmong(const QStringList &fileNames);
    /// The folder the archive commands work in, and the names @p names have there. In Find's
    /// results (files of any folders) it is the folder all of them are below. False: there is
    /// none, the user was told.
    bool archiveSource(const QStringList &names, QUrl *folder, QStringList *below);
    /** Calculate the occupied space of the currently selected items and show a dialog. */
    void calcSpace();
    /** Calculate the occupied space of the current item without dialog. */
    void quickCalcSpace();
    /// Panero: clear the marks after copy, move, pack and open (Total Commander, D-022;
    /// Look&Feel/UnselectBeforeOperation). The marks can be restored (Restore Selection).
    void unselectAfterOperation(KrPanel *source = nullptr);
    void properties();
    void cut() {
        copyToClipboard(true);
    }
    void copyToClipboard(bool move = false);
    /// The marked files (or the current one) to work with. When some have a name no program can
    /// find them by, says so and offers to go on without them; empty: nothing to do.
    QStringList markedNames();
    void pasteFromClipboard();
    void syncOtherPanel();
    /** Disable refresh if panel is not visible. */
    void setPaused(bool paused);

public:
    explicit ListPanelFunc(ListPanel *parent);
    ~ListPanelFunc() override;

    FileSystem* files();  // return a pointer to the filesystem
    QUrl virtualDirectory(); // return the current URL (simulated when panel is paused)

    FileItem* getFileItem(KrViewItem *item);
    FileItem* getFileItem(const QString& name);

    void refreshActions();
    void runService(const KService &service, const QList<QUrl>& urls);
    void displayOpenWithDialog(const QList<QUrl>& urls);
    QUrl browsableArchivePath(const QString &);
    void deleteFiles(bool moveToTrash);

    ListPanelFunc* otherFunc();
    bool atHome();

    /** Ask user for confirmation before deleting files. Returns only confirmed files.*/
    static QList<QUrl> confirmDeletion(const QList<QUrl> &urls, bool moveToTrash,
                                       bool virtualFS, bool showPath, bool trashUnavailable = false,
                                       const QSet<QString> &folders = {});
    /// The viewer's question for one photo at @p path (always asked on cloud drives, D-048).
    static bool confirmImageDeletion(QWidget *parent, const QString &path, bool moveToTrash);
    /// The same for the photos @p paths at once (Similar Photos, PH-8).
    static bool confirmImageDeletion(QWidget *parent, const QStringList &paths, bool moveToTrash);
    /// How the image viewer starts: showing the photo, or in Print or Photo Sheet (D-053).
    enum class ViewerStart { View, Print, Sheet, Pdf, Edit, Slideshow };
    /// Opens the image viewer on @p name, in @p mode.
    bool openImageViewer(const QString &name, ViewerStart mode = ViewerStart::View);
    /// FM-1: runs the file-type action @p id (PaneroTypeActions) on the files
    /// @p names of this panel, from the context menu or Quick View.
    void typeAction(const QString &id, const QStringList &names, const QString &position = QString());
    /// Opens the PDF @p name in Panero PDF (D-057 F1) at @p position (a page,
    /// from 1); false when it is not a local PDF or the tool is missing.
    bool openPdf(const QString &name, const QString &position = QString());
    /// Opens the video or audio file @p name in Panero Player (TOOLS-SPEC §3.1)
    /// at @p position (ms; empty: where it was left); false when it is not a
    /// local video or audio file or the tool is missing.
    bool openPlayer(const QString &name, const QString &position = QString());
    /// Panero Text (Phase 31) for a local text file, at line @p position;
    /// false when the file is not text or the tool is not installed.
    bool openText(const QUrl &url, const QString &position = QString());

protected slots:
    // Load the current url from history and refresh filesystem and panel to it
    void doRefresh();
    void slotFileCreated(KJob *job, const QUrl filePath); // a file has been created by askEditFile() or slotStatEdit()
    void historyGotoPos(int pos);
    void clipboardChanged(QClipboard::Mode mode);
    // Update the directory size in view
    void slotSizeCalculated(const QUrl &url, KIO::filesize_t size);
    // Get some information about a file that is going to be edited
    // and perform some steps before the edition
    void slotStatEdit(KJob* job);


protected:
    /// pack with @p suggestedFolder as the archive's folder in the dialog
    void packTo(const QUrl &suggestedFolder);
    QUrl cleanPath(const QUrl &url);
    bool isSyncing(const QUrl &url);
    // when externallyExecutable == true, the file can be executed or opened with other software
    void openFileNameInternal(const QString &name, bool externallyExecutable);
    void openUrlInternal(const QUrl &url, const QString& makeCurrent,
                         bool immediately, bool manuallyEntered);
    void runCommand(const QString& cmd);

    ListPanel*               panel;     // our ListPanel
    DirHistoryQueue*         history;
    FileSystem*              fileSystemP;      // pointer to fileSystem.
    QTimer                   delayTimer;
    QUrl                     syncURL;
    bool                     urlManuallyEntered;

    static QPointer<ListPanelFunc> copyToClipboardOrigin;

private:
    void defaultOrAlternativeDeleteFiles(bool invert);
    bool getSelectedFiles(QStringList& args);
    SizeCalculator *createAndConnectSizeCalculator(const QList<QUrl> &urls);
    bool _isPaused; // do not refresh while panel is not visible
    bool _refreshAfterPaused; // refresh after not paused anymore
    QPointer<SizeCalculator> _quickSizeCalculator;
};

#endif

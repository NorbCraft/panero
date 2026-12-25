/*
    SPDX-FileCopyrightText: 2001 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2001 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "krslots.h"
#include "Dialogs/paneromessage.h"
#include "ToolKit/paneromaximized.h"
#include "panerowording.h"
#include "Dialogs/panerocopypopup.h"
#include "Dialogs/paneromultirenamedialog.h"

#include <QStandardPaths>
#include "paneropackageinstaller.h"

#include <QFileInfo>
#include <QMimeDatabase>

// QtCore
#include <QDesktopServices>
#include <QDir>
#include <QPoint>
#include <QStringList>
#include <QList>
#include <QEvent>
#include <QTemporaryFile>
// QtGui
#include <QPixmapCache>
#include <QKeyEvent>
// QtWidgets
#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>

#include <KConfigCore/KSharedConfig>
#include <KCoreAddons/KShell>
#include <KI18n/KLocalizedString>
#include <KWidgetsAddons/KToggleAction>
#include <KWidgetsAddons/KMessageBox>
#include <utility>

#include "defaults.h"
#include "icon.h"
#include "kractions.h"
#include "krservices.h"
#include "krtrashhandler.h"
#include "krusader.h"
#include "krusaderview.h"
#include "panelmanager.h"

#include "ActionMan/actionman.h"
#include "BookMan/krbookmarkbutton.h"
#include "BookMan/krbookmarkhandler.h"
#include "paneronavigation.h"
#include "Dialogs/krdialogs.h"
#include "Dialogs/krspecialwidgets.h"
#include "Dialogs/krspwidgets.h"
#include "panerospaceview.h"
#include "FileSystem/fileitem.h"
#include "FileSystem/filesystem.h"
#include "FileSystem/filesystemprovider.h"
#include "FileSystem/krquery.h"
#include "GUI/dirhistorybutton.h"
#include "GUI/kcmdline.h"
#include "GUI/kfnkeys.h"
#include "GUI/krusaderstatus.h"
#include "GUI/mediabutton.h"
#include "GUI/terminaldock.h"
#include "Tools/panerowindowfront.h"

#include <KIOGui/KIO/CommandLauncherJob>
#include "Konfigurator/konfigurator.h"
#include "Locate/locate.h"
#include "MountMan/kmountman.h"
#include "Panel/PanelView/krselectionmode.h"
#include "Panel/PanelView/krview.h"
#include "Panel/PanelView/krviewfactory.h"
#include "Panel/PanelView/krviewitem.h"
#include "Panel/listpanel.h"
#include "Panel/panelfunc.h"
#include "Search/krsearchdialog.h"
#include "Search/krsearchmod.h"
#include "Splitter/combiner.h"
#include "Splitter/splitter.h"
#include "Dialogs/paneropopupparts.h"
#include "FileSystem/paneroslowpaths.h"
#ifdef Q_OS_WIN
#include "Panel/panerowinshell.h"
#endif

#ifdef SYNCHRONIZER_ENABLED
    #include "Synchronizer/synchronizergui.h"
#endif


#define ACTIVE_VIEW _mainWindow->activeView()

static const QStringList kKioSupportCompareApps = {"kdiff3", "kompare"};


KrSlots::KrSlots(QObject *parent) : QObject(parent), _mainWindow(krApp)
{
}

void KrSlots::sendFileByEmail(const QList<QUrl> &urls)
{
    if (urls.count() == 0) {
        PaneroMessage::error(nullptr, i18n("There is no file to send. Mark the files first."));
        return;
    }

    QString mailProg;
    QStringList lst = KrServices::supportedTools();
    if (lst.contains("MAIL")) mailProg = lst[lst.indexOf("MAIL") + 1];
    else {
        PaneroMessage::error(nullptr, i18n("Panero cannot find a supported mail client. Please install one to your path. Hint: Panero supports KMail."));
        return;
    }

    QString subject, separator;
    foreach(const QUrl &url, urls) {
        subject += separator + url.fileName();
        separator = ',';
    }
    subject = i18np("Sending file: %2", "Sending files: %2", urls.count(), subject);

    KProcess proc;

    QString executable = QUrl::fromLocalFile(mailProg).fileName();
    if (executable == QStringLiteral("kmail")) {
        proc << mailProg << "--subject"
        << subject;
        foreach(const QUrl &url2, urls)
        proc << "--attach" << url2.toDisplayString();
    } else if (executable == QStringLiteral("thunderbird")) {
        QString param = "attachment=\'";
        separator = "";
        foreach(const QUrl &url2, urls) {
            param += separator + url2.toDisplayString();
            separator = ',';
        }
        param += "\',subject=\'" + subject + "\'";
        proc << mailProg << "--compose" << param;
    } else if (executable == QStringLiteral("evolution")) {
        QString param = "mailto:?cc=&subject=" + subject + "&attach=";
        separator = "";
        foreach(const QUrl &url2, urls) {
            param += separator + url2.toDisplayString();
            separator = "&attach=";
        }
        proc << mailProg << param + "";
    }

    if (!proc.startDetached())
        PaneroMessage::error(nullptr, i18n("Error executing %1.", mailProg));
}

void KrSlots::compareContent()
{
    const QStringList lstLeft = LEFT_PANEL->getSelectedNames();
    const QStringList lstRight = RIGHT_PANEL->getSelectedNames();
    const QStringList lstActive = ACTIVE_PANEL->gui->isLeft() ? lstLeft : lstRight;
    QUrl name1, name2;

    if (lstLeft.count() == 1 && lstRight.count() == 1) {
        // first, see if we've got exactly 1 selected file in each panel:
        name1 = LEFT_PANEL->func->files()->getUrl(lstLeft[0]);
        name2 = RIGHT_PANEL->func->files()->getUrl(lstRight[0]);
    } else if (lstActive.count() == 2) {
        // next try: are in the current panel exactly 2 files selected?
        name1 = ACTIVE_PANEL->func->files()->getUrl(lstActive[0]);
        name2 = ACTIVE_PANEL->func->files()->getUrl(lstActive[1]);
    } else if (ACTIVE_PANEL->otherPanel()->func->files()->getFileItem(ACTIVE_VIEW->getCurrentItem())) {
        // next try: is in the other panel a file with the same name?
        // (Panero: always left panel first, so the comparison sides are predictable)
        name1 = LEFT_PANEL->func->files()->getUrl(ACTIVE_VIEW->getCurrentItem());
        name2 = RIGHT_PANEL->func->files()->getUrl(ACTIVE_VIEW->getCurrentItem());
    } else  {
        // if we got here, then we can't be sure what file to diff
        PaneroMessage::error(nullptr, "<qt>" + i18n("Do not know which files to compare.") + "<br/><br/>" + i18n("To compare two files by content, you can either:<ul><li>Select one file in the left panel, and one in the right panel.</li><li>Select exactly two files in the active panel.</li><li>Make sure there is a file in the other panel, with the same name as the current file in the active panel.</li></ul>") + "</qt>");

        return;
    }

    // else implied: all ok, let's call an external program to compare files
    // but if any of the files isn't local, download it first
    compareContent(name1, name2);
}

bool downloadToTemp(const QUrl &url, QString &dest) {
    QTemporaryFile tmpFile;
    tmpFile.setAutoRemove(false);
    if (tmpFile.open()) {
        dest = tmpFile.fileName();
        KIO::Job* job = KIO::file_copy(url, QUrl::fromLocalFile(dest), -1,
                                       KIO::Overwrite | KIO::HideProgressInfo);
        if(!job->exec()) {
            PaneroMessage::error(krApp, i18n("Panero is unable to download %1", url.fileName()));
            return false;
        }
        return true;
    }
    return false;
}

// Panero: find the content comparison tool (configured path, else KDiff3, Kompare, xxdiff)
static QString findDiffTool()
{
#ifdef Q_OS_WIN
    // (their installers do not add them to PATH)
    const QString configured = KConfigGroup(krConfig, "Dependencies").readEntry("diff utility", QString());
    if (QFileInfo(configured).isFile())
        return configured;
    for (const char *folder : {"ProgramFiles", "ProgramFiles(x86)", "LOCALAPPDATA"}) {
        const QString place = QDir::fromNativeSeparators(qEnvironmentVariable(folder)) + QLatin1String(qstrcmp(folder, "LOCALAPPDATA") == 0 ? "/Programs/" : "/");
        for (const char *program : {"WinMerge/WinMergeU.exe", "KDiff3/bin/kdiff3.exe", "KDiff3/kdiff3.exe"}) {
            if (QFileInfo(place + QLatin1String(program)).isFile())
                return place + QLatin1String(program);
        }
    }
#endif
    const QStringList lst = KrServices::supportedTools();
    const int i = lst.indexOf("DIFF");
    return i >= 0 ? lst.value(i + 1) : QString();
}

// Panero: offer to install KDiff3 through PackageKit; true once a diff tool is available
static bool offerKDiff3Install()
{
#ifdef Q_OS_WIN
    if (PaneroMessage::questionTwoActions(krApp,
            i18n("<p>Comparing files by content needs <b>WinMerge</b> or <b>KDiff3</b>, and neither is installed. Both are free.</p>"),
            i18n("Install WinMerge?"), KGuiItem(i18n("Get WinMerge"), QStringLiteral("download")), KStandardGuiItem::cancel())
        != KMessageBox::PrimaryAction)
        return false;
    QDesktopServices::openUrl(QUrl(QStringLiteral("https://winmerge.org/downloads/")));
    while (findDiffTool().isEmpty()) {
        if (PaneroMessage::questionTwoActions(krApp, i18n("<p>Install WinMerge from the page that opened, then click <b>Compare</b>.</p>"),
                                              i18n("Compare by Content"), KGuiItem(i18n("Compare"), QStringLiteral("kr_comparedirs")),
                                              KStandardGuiItem::cancel())
            != KMessageBox::PrimaryAction)
            return false;
    }
    return true;
#endif
    for (;;) {
        const auto answer = PaneroMessage::questionTwoActions(krApp,
            i18n("<p>Comparing files by content uses <b>KDiff3</b>, which is not installed.</p>"
                 "<p>Install KDiff3 now? It is installed from your system's software sources; "
                 "your system will ask you to authorize the installation.</p>"),
            i18n("Install KDiff3?"),
            KGuiItem(i18n("Install"), QStringLiteral("download")), KStandardGuiItem::cancel());
        if (answer != KMessageBox::PrimaryAction)
            return false;

        QString error;
        const auto result = PaneroPackageInstaller::install(krApp, QStringLiteral("kdiff3"), QStringLiteral("KDiff3"), &error);
        if (result == PaneroPackageInstaller::Result::Cancelled)
            return false;
        if (!findDiffTool().isEmpty())
            return true; // installed (or it was there all along)

        // no automatic installation possible: give actionable guidance and a retry path
        QString reason = error.toHtmlEscaped();
        if (result == PaneroPackageInstaller::Result::AlreadyInstalled)
            reason = i18n("The KDiff3 package is installed, but the <tt>kdiff3</tt> program was not found. "
                          "You can set its location in <b>Configure Panero &gt; Dependencies</b>.");
        else if (reason.isEmpty())
            reason = i18n("KDiff3 could not be installed automatically.");
        const QString message = QStringLiteral("<p>%1</p>").arg(reason)
            + i18n("<p>You can install KDiff3 with the <b>Software</b> application, or in a terminal with:</p>"
                   "<p><tt>sudo apt install kdiff3</tt></p><p>Click <b>Retry</b> afterwards.</p>");
        const auto retry = PaneroMessage::warningTwoActions(krApp, message, i18n("KDiff3 Not Installed"),
                                                          KGuiItem(i18n("Retry"), QStringLiteral("view-refresh")),
                                                          KStandardGuiItem::cancel());
        if (retry != KMessageBox::PrimaryAction)
            return false;
        if (!findDiffTool().isEmpty())
            return true;
    }
}

void KrSlots::compareContent(const QUrl& url1, const QUrl& url2)
{
    QString diffProg = findDiffTool();
    if (diffProg.isEmpty()) {
        if (!offerKDiff3Install())
            return;
        diffProg = findDiffTool();
        if (diffProg.isEmpty())
            return;
        // the files may have changed while installing: revalidate before comparing
        for (const QUrl &url : {url1, url2}) {
            if (url.isLocalFile() && !QFileInfo::exists(url.toLocalFile())) {
                PaneroMessage::error(krApp, i18n("%1 no longer exists.", url.toDisplayString(QUrl::PreferLocalFile)));
                return;
            }
        }
    }

    // a folder can only be compared with a folder, a file with a file
    if (url1.isLocalFile() && url2.isLocalFile()) {
        const QFileInfo fi1(url1.toLocalFile()), fi2(url2.toLocalFile());
        if (fi1.isDir() != fi2.isDir()) {
            PaneroMessage::error(krApp, i18n("A folder can only be compared with a folder, and a file with a file."));
            return;
        }
        if (!fi1.isDir()) {
            // be honest about what a text diff tool can do with binary formats (CAD, images, ...)
            QMimeDatabase db;
            const bool text1 = db.mimeTypeForFile(fi1).inherits(QStringLiteral("text/plain"));
            const bool text2 = db.mimeTypeForFile(fi2).inherits(QStringLiteral("text/plain"));
            if (!text1 || !text2) {
                if (PaneroMessage::warningContinueCancel(krApp,
                        i18n("<p>At least one of the files is not a text file.</p><p>%1 compares files line by line; "
                             "for binary formats (for example CAD models, images or archives) it can only show "
                             "whether the files differ, not what changed in them.</p>",
                             QFileInfo(diffProg).fileName()),
                        i18n("Compare by Content"), KStandardGuiItem::cont(), KStandardGuiItem::cancel(),
                        QStringLiteral("PaneroCompareBinaryFiles")) != KMessageBox::Continue)
                    return;
            }
        }
    }

    QString tmp1;
    QString tmp2;
    if (kKioSupportCompareApps.contains(QUrl::fromLocalFile(diffProg).fileName())) {
        tmp1 = url1.toDisplayString();
        tmp2 = url2.toDisplayString();
    } else {
        if (!url1.isLocalFile()) {
            if (!downloadToTemp(url1, tmp1)) {
                return;
            }
        } else tmp1 = QDir::toNativeSeparators(url1.toLocalFile());
        if (!url2.isLocalFile()) {
            if (!downloadToTemp(url2, tmp2)) {
                if (!url1.isLocalFile()) {
                    QFile::remove(tmp1);
                }
                return;
            }
        } else tmp2 = QDir::toNativeSeparators(url2.toLocalFile());
    }

    // (KDiff3 and Kompare fetch a file themselves: there the texts are addresses, nothing to delete)
    const bool fetched = !kKioSupportCompareApps.contains(QUrl::fromLocalFile(diffProg).fileName());
    auto *p = new KrProcess(fetched && !url1.isLocalFile() ? tmp1 : QString(), fetched && !url2.isLocalFile() ? tmp2 : QString());
    *p << diffProg << tmp1 << tmp2;
    p->start();
    if (!p->waitForStarted()) {
        PaneroMessage::error(nullptr, i18n("Error executing %1.", diffProg));
    }
}

// GUI toggle slots
void KrSlots::toggleFnkeys()
{
    if (MAIN_VIEW->fnKeys()->isVisible())
        MAIN_VIEW->fnKeys()->hide();
    else MAIN_VIEW->fnKeys()->show();
}

void KrSlots::toggleCmdline()
{
    if (MAIN_VIEW->cmdLine()->isVisible()) MAIN_VIEW->cmdLine()->hide();
    else MAIN_VIEW->cmdLine()->show();
}

void KrSlots::updateStatusbarVisibility()
{
    krApp->statusBar()->setVisible(KrActions::actShowStatusBar->isChecked());
}

void KrSlots::toggleTerminal()
{
    MAIN_VIEW->setTerminalEmulator(KrActions::actToggleTerminal->isChecked());
}

void KrSlots::insertFileName(bool fullPath)
{
    QString filename = ACTIVE_VIEW->getCurrentItem();
    if (filename.isEmpty()) {
        return;
    }

    if (fullPath) {
        const QString path = FileSystem::ensureTrailingSlash(ACTIVE_PANEL->virtualPath())
                                 .toDisplayString(QUrl::PreferLocalFile);
        filename = path + filename;
    }

    filename = KrServices::quote(filename);

    if (MAIN_VIEW->cmdLine()->isVisible() || !MAIN_VIEW->terminalDock()->isTerminalVisible()) {
        QString current = MAIN_VIEW->cmdLine()->text();
        if (current.length() != 0 && !current.endsWith(' '))
            current += ' ';
        MAIN_VIEW->cmdLine()->setText(current + filename);
        MAIN_VIEW->cmdLine()->setFocus();
    } else if (MAIN_VIEW->terminalDock()->isTerminalVisible()) {
        filename = ' ' + filename + ' ';
        MAIN_VIEW->terminalDock()->sendInput(filename, false);
        MAIN_VIEW->terminalDock()->setFocus();
    }
}

void KrSlots::refresh(const QUrl &u)
{
    ACTIVE_FUNC->openUrl(u);
}

void KrSlots::runKonfigurator(bool firstTime, const QString &startPage)
{
    auto *konfigurator = new Konfigurator(firstTime, startPage);
    connect(konfigurator, &Konfigurator::configChanged, this, &KrSlots::configChanged);

    //FIXME - no need to exec
    konfigurator->exec();

    delete konfigurator;
}

void KrSlots::configChanged(bool isGUIRestartNeeded)
{
    krConfig->sync();

    if (isGUIRestartNeeded) {
        krApp->setUpdatesEnabled(false);
        KConfigGroup group(krConfig, "Look&Feel");
        FileItem::loadUserDefinedFolderIcons(group.readEntry("Load User Defined Folder Icons", _UserDefinedFolderIcons));

        bool leftActive = ACTIVE_PANEL->gui->isLeft();
        MAIN_VIEW->leftManager()->slotRecreatePanels();
        MAIN_VIEW->rightManager()->slotRecreatePanels();
        if(leftActive)
            LEFT_PANEL->slotFocusOnMe();
        else
            RIGHT_PANEL->slotFocusOnMe();
        MAIN_VIEW->fnKeys()->updateShortcuts();
        KrSelectionMode::resetSelectionHandler();
        krApp->setUpdatesEnabled(true);
    }

    krApp->setTray();

    // really ugly, but reload the Fn keys just in case - csaba: any better idea?
    MAIN_VIEW->fnKeys()->updateShortcuts();

    const bool showHidden = KConfigGroup(krConfig, "Look&Feel")
                                .readEntry("Show Hidden", KrActions::actToggleHidden->isChecked());

    if (showHidden != KrActions::actToggleHidden->isChecked()) {
        KrActions::actToggleHidden->setChecked(showHidden);
        MAIN_VIEW->leftManager()->reloadConfig();
        MAIN_VIEW->rightManager()->reloadConfig();
    }
}

void KrSlots::showHiddenFiles(bool show)
{
    KConfigGroup group(krConfig, "Look&Feel");
    group.writeEntry("Show Hidden", show);

    MAIN_VIEW->leftManager()->reloadConfig();
    MAIN_VIEW->rightManager()->reloadConfig();
}

void KrSlots::swapPanels()
{
    QUrl leftURL = LEFT_PANEL->virtualPath();
    QUrl rightURL = RIGHT_PANEL->virtualPath();

    LEFT_PANEL->func->openUrl(rightURL);
    RIGHT_PANEL->func->openUrl(leftURL);
}

void KrSlots::toggleSwapSides()
{
    MAIN_VIEW->swapSides();
}

void KrSlots::findInPanel()
{
    ACTIVE_PANEL->gui->showSearchBar();
}

void KrSlots::search()
{
    if (KrSearchDialog::SearchDialog != nullptr) {
        KConfigGroup group(krConfig, "Search");
        if (group.readEntry("Window Maximized",  false))
            PaneroMaximized::show(KrSearchDialog::SearchDialog);
        else
            KrSearchDialog::SearchDialog->showNormal();

        PaneroWindowFront::bring(KrSearchDialog::SearchDialog);
    } else
        KrSearchDialog::SearchDialog = new KrSearchDialog();
}

void KrSlots::locate()
{
    if (!KrServices::cmdExist("locate")) {
        PaneroMessage::error(krApp, PANERO_TEXT(i18n("Panero cannot find the 'locate' command. Install the "
                                                   "plocate package to search with Locate."),
                                              i18n("Cannot find the 'locate' command. Please install it, "
                                                   "or set its path in Settings")));
        return;
    }

    if (LocateDlg::LocateDialog != nullptr) {
        LocateDlg::LocateDialog->showNormal();
        PaneroWindowFront::bring(LocateDlg::LocateDialog);
        LocateDlg::LocateDialog->reset();
    } else
        LocateDlg::LocateDialog = new LocateDlg(krApp);
}

void KrSlots::runTerminal(const QString & dir)
{
    KProcess proc;
    proc.setWorkingDirectory(dir);
    KConfigGroup group(krConfig, "General");
    QString term = group.readEntry("Terminal", _Terminal);
    QStringList sepdArgs = KShell::splitArgs(term, KShell::TildeExpand);
    // Panero: the default (konsole) is not installed on GNOME/Zorin desktops; when the
    // configured terminal is missing, use the desktop's default terminal
#ifdef Q_OS_WIN
    // Windows: Windows Terminal, else PowerShell, else Command Prompt (all start in "dir")
    if (!sepdArgs.isEmpty() && QStandardPaths::findExecutable(sepdArgs.first()).isEmpty()) {
        for (const QStringList &candidate : {QStringList{QStringLiteral("wt"), QStringLiteral("-d"), QStringLiteral("%d")},
                                             QStringList{QStringLiteral("powershell")}, QStringList{QStringLiteral("cmd")}}) {
            if (!QStandardPaths::findExecutable(candidate.first()).isEmpty()) {
                term = candidate.join(QLatin1Char(' '));
                sepdArgs = candidate;
                break;
            }
        }
    }
#endif
    if (!sepdArgs.isEmpty() && QStandardPaths::findExecutable(sepdArgs.first()).isEmpty()) {
        for (const QString &candidate : {QStringLiteral("x-terminal-emulator"), QStringLiteral("gnome-terminal"),
                                         QStringLiteral("kgx"), QStringLiteral("ptyxis"), QStringLiteral("konsole"),
                                         QStringLiteral("xfce4-terminal"), QStringLiteral("tilix"), QStringLiteral("xterm")}) {
            if (!QStandardPaths::findExecutable(candidate).isEmpty()) {
                term = candidate;
                sepdArgs = QStringList{candidate};
                break;
            }
        }
    }
    if (sepdArgs.isEmpty()) {
        PaneroMessage::error(krMainWindow,
                           i18nc("Arg is a string containing the bad quoting.",
                                 "Bad quoting in terminal command:\n%1", term));
        return;
    }
    for (int i = 0; i < sepdArgs.size(); i++) {
        if (sepdArgs[i] == "%d") {
            sepdArgs[i] = dir;
        }
    }
#ifdef Q_OS_WIN
    // its own console window, even when Panero's output is redirected
    if (!PaneroWinShell::startInNewConsole(sepdArgs, dir))
        PaneroMessage::error(krApp, i18n("Error executing %1.", term));
    return;
#endif
    proc << sepdArgs;
    if (!proc.startDetached())
        PaneroMessage::error(krApp, i18n("Error executing %1.", term));
}

void KrSlots::newWindow()
{
    QStringList arguments{QStringLiteral("--new-window")};
    // (a comma separates tabs there)
    const auto folder = [](PanelManager *side) {
        return side->currentPanel()->virtualPath().toString(QUrl::FullyEncoded).replace(QLatin1Char(','), QLatin1String("%2C"));
    };
    arguments << QStringLiteral("--left=") + folder(LEFT_MNG) << QStringLiteral("--right=") + folder(RIGHT_MNG);
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    // as the desktop starts programs, so that the window comes to the front
    auto *job = new KIO::CommandLauncherJob(appImage.isEmpty() ? QCoreApplication::applicationFilePath() : appImage, arguments, this);
    job->setDesktopName(QStringLiteral(PANERO_APP_ID));
    connect(job, &KJob::result, this, [job]() {
        if (job->error())
            PaneroMessage::error(krMainWindow, i18n("Panero could not open a new window: %1", job->errorString()));
    });
    job->start();
}

void KrSlots::homeTerminal()
{
    runTerminal(QDir::homePath());
}

void KrSlots::multiRename()
{
    // Panero: built-in Multi-Rename with Total Commander's patterns (D-019);
    // KRename is offered from the dialog when it is installed
    FileSystem *files = ACTIVE_FUNC->files();
    if (files->type() == FileSystem::FS_VIRTUAL) {
        PaneroMessage::information(krApp, i18n("Multi-Rename works on the files of one folder. Open the folder the files are in."));
        return;
    }
    QStringList names = ACTIVE_PANEL->gui->getSelectedNames();
    names.removeAll(QStringLiteral(".."));
    if (names.isEmpty())
        return;
    QList<PaneroMultiRenameDialog::Entry> entries;
    QSet<QString> selected(names.begin(), names.end());
    for (const QString &name : qAsConst(names)) {
        FileItem *file = files->getFileItem(name);
        if (!file)
            continue;
        PaneroMultiRenameDialog::Entry e;
        e.name = file->getName();
        e.isDir = file->isDir();
        e.modified = QDateTime::fromSecsSinceEpoch(qint64(file->getModificationTime()));
        e.size = qint64(file->getSize());
        entries << e;
    }
    QSet<QString> others;
    for (FileItem *file : files->fileItems()) {
        if (!selected.contains(file->getName()))
            others.insert(file->getName());
    }
    auto *dialog = new PaneroMultiRenameDialog(krApp, files->currentDirectory(), entries, others);
    connect(dialog, &PaneroMultiRenameDialog::renamed, this, [](const QUrl &folder) {
        // panels on this folder show the new names (cloud folders have no watcher)
        FileSystemProvider::instance().refreshFilesystems(folder, false);
    });
    dialog->show();
}

void KrSlots::rootKrusader()
{
    if (PaneroMessage::warningContinueCancel(
            krApp, i18n("Improper operations in root mode can damage your operating system.\n"
                        "Furthermore, running UI applications as root is insecure and can "
                        "allow attackers to gain root access."),
            QString(), KStandardGuiItem::cont(), KStandardGuiItem::cancel(), "Confirm Root Mode",
            KMessageBox::Notify | KMessageBox::Dangerous) != KMessageBox::Continue)
        return;

    if (!KrServices::isExecutable(KDESU_PATH)) {
        PaneroMessage::error(krApp,
            i18n("Cannot start root mode Panero, %1 not found or not executable. "
                 "Please verify that kde-cli-tools are installed.", QString(KDESU_PATH)));
        return;
    }

    KProcess proc;
    proc << KDESU_PATH << "-c" << QApplication::instance()->applicationFilePath()
    + " --left=" + KrServices::quote(LEFT_PANEL->virtualPath().toDisplayString(QUrl::PreferLocalFile))
    + " --right=" + KrServices::quote(RIGHT_PANEL->virtualPath().toDisplayString(QUrl::PreferLocalFile));

    if (!proc.startDetached())
        PaneroMessage::error(nullptr, i18n("Error executing %1.", proc.program()[0]));
}

void KrSlots::slotSplit()
{
    const QStringList list = ACTIVE_PANEL->gui->getSelectedNames();
    QString name;

    // first, see if we've got exactly 1 selected file, if not, try the current one
    if (list.count() == 1) name = list[0];

    if (name.isEmpty()) {
        // if we got here, then one of the panel can't be sure what file to diff
        PaneroMessage::error(nullptr, i18n("Do not know which file to split."));
        return;
    }

    QUrl fileURL = ACTIVE_FUNC->files()->getUrl(name);
    if (fileURL.isEmpty())
        return;

    if (ACTIVE_FUNC->files()->getFileItem(name)->isDir()) {
        PaneroMessage::error(krApp, i18n("You cannot split a folder."));
        return;
    }

    // Panero (D-059 P5): the part size as choices, the folder, and what will be made
    const KIO::filesize_t fileSize = ACTIVE_FUNC->files()->getFileItem(name)->getSize();
    if (!fileSize) {
        PaneroMessage::error(krApp, i18n("“%1” is empty: there is nothing to split.", name));
        return;
    }
    const bool onePanel = MAIN_VIEW->isOnePanel();
    const QUrl current = ACTIVE_PANEL->virtualPath();
    const QUrl suggested = onePanel ? current : ACTIVE_PANEL->otherPanel()->virtualPath();
    KConfigGroup cfg(krConfig, "Splitter");
    const QList<QPair<QString, KIO::filesize_t>> sizes{{i18n("1 MiB"), KIO::filesize_t(1) << 20},
                                                       {i18n("100 MiB"), KIO::filesize_t(100) << 20},
                                                       {i18n("700 MiB"), KIO::filesize_t(700) << 20},
                                                       {i18n("4 GiB"), (KIO::filesize_t(4) << 30) - 1}}; // fits FAT32
    QStringList labels;
    for (const auto &size : sizes)
        labels << size.first;
    labels << i18n("Other");
    int lastChoice = qBound(0, cfg.readEntry("Part Size Choice", 2), int(sizes.size()));
    while (lastChoice > 0 && lastChoice < sizes.size() && sizes.at(lastChoice).second >= fileSize)
        --lastChoice; // the file itself fits into such a part: the next smaller one

    PaneroPopup popup(MAIN_VIEW, PaneroPopup::Question, i18n("Split “%1”", name),
                      i18n("%1, into parts that can be combined again.", KIO::convertSize(fileSize)));
    popup.setObjectName(QStringLiteral("paneroSplit"));
    popup.setBadgeIcon(QIcon::fromTheme(QStringLiteral("split")));
    auto *choice = new PaneroSegments(labels, lastChoice, &popup);
    choice->button(3)->setToolTip(i18n("The largest part a USB stick formatted with FAT32 can hold"));
    auto *other = new QSpinBox(&popup);
    other->setObjectName(QStringLiteral("paneroSplitOther"));
    other->setRange(1, 1000000);
    other->setSuffix(i18nc("size unit after a number", " MiB"));
    other->setValue(cfg.readEntry("Part Size MiB", 50));
    PaneroPopupParts::styleField(other);
    auto *path = new PaneroPathField(&popup);
    path->setObjectName(QStringLiteral("paneroSplitPath"));
    path->setText(PaneroPathField::display(suggested));
    popup.addContent(PaneroPopupParts::form(&popup, {{i18n("Part size"), choice}, {QString(), other}, {i18n("Save in"), path}}));
    QLabel *note = PaneroPopupParts::note(QString(), &popup);
    popup.addContent(note);
    popup.setMinimumWidth(560);
    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    QPushButton *go = popup.addButton(i18n("Split"), QIcon::fromTheme(QStringLiteral("split")), 1, PaneroPopup::Primary);

    auto partSize = [&]() -> KIO::filesize_t {
        const int i = choice->current();
        return i >= 0 && i < sizes.size() ? sizes[i].second : KIO::filesize_t(other->value()) << 20;
    };
    auto update = [&]() {
        other->setVisible(choice->current() == int(sizes.size()));
        const KIO::filesize_t part = partSize();
        const KIO::filesize_t parts = part ? qMax<KIO::filesize_t>(1, (fileSize + part - 1) / part) : 0;
        QString text = parts == 1 ? i18n("One part, “%1.001”, and “%1.crc” to check it.", name)
                                  : i18n("%1 parts, “%2.001” to “%2.%3”, and “%2.crc” to check them.", QString::number(parts), name,
                                         QString::number(parts).rightJustified(3, QLatin1Char('0')));
        const QUrl folder = path->url(current);
        bool ok = folder.isValid() && !path->text().trimmed().isEmpty();
        if (ok && folder.isLocalFile() && !PaneroSlowPaths::isSlowPath(folder.toLocalFile())) {
            const QFileInfo info(folder.toLocalFile());
            if (info.exists() && !info.isDir()) {
                text = i18n("“%1” is a file, not a folder.", info.fileName());
                ok = false;
            } else if (!info.exists()) {
                text += QLatin1Char(' ') + i18n("The folder “%1” will be made.", info.fileName());
            }
        }
        note->setText(text);
        go->setEnabled(ok && part > 0);
        popup.updateSize();
    };
    connect(choice, &PaneroSegments::currentChanged, &popup, update);
    connect(other, QOverload<int>::of(&QSpinBox::valueChanged), &popup, update);
    connect(path, &PaneroPathField::textChanged, &popup, update);
    update();
    const int answer = popup.run();
    const QUrl dest = path->url(current);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: split popup answer=%d size=%llu dest=%s\n", answer, static_cast<unsigned long long>(partSize()),
                qPrintable(dest.toDisplayString(QUrl::PreferLocalFile)));
    if (answer != 1)
        return;
    cfg.writeEntry("Part Size Choice", choice->current());
    cfg.writeEntry("Part Size MiB", other->value());
    if (dest.isLocalFile() && !PaneroSlowPaths::isSlowPath(dest.toLocalFile()) && !QFileInfo::exists(dest.toLocalFile())
        && !QDir().mkpath(dest.toLocalFile())) {
        PaneroMessage::error(MAIN_VIEW, i18n("Panero cannot make the folder “%1”.", dest.toDisplayString(QUrl::PreferLocalFile)));
        return;
    }

    Splitter split(MAIN_VIEW, fileURL, dest, false);
    split.split(partSize());

    if (dest.matches(ACTIVE_PANEL->otherPanel()->virtualPath(), QUrl::StripTrailingSlash))
        ACTIVE_PANEL->otherPanel()->func->refresh();
    else if (dest.matches(current, QUrl::StripTrailingSlash))
        ACTIVE_FUNC->refresh();
}

void KrSlots::slotCombine()
{
    const QStringList list = ACTIVE_PANEL->gui->getSelectedNames();
    if (list.isEmpty()) {
        PaneroMessage::error(nullptr, i18n("Do not know which files to combine."));
        return;
    }

    QUrl          baseURL;
    bool          unixStyle = false;
    bool          windowsStyle = false;
    QString       commonName;
    int           commonLength = 0;

    /* checking splitter names */
    for (const auto & it : list) {
        QUrl url = ACTIVE_FUNC->files()->getUrl(it);
        if (url.isEmpty())
            return;

        if (ACTIVE_FUNC->files()->getFileItem(it)->isDir()) {
            PaneroMessage::error(krApp, i18n("You cannot combine a folder."));
            return;
        }

        if (!unixStyle) {
            QString name = url.fileName();
            int extPos = name.lastIndexOf('.');
            QString ext = name.mid(extPos + 1);
            name.truncate(extPos);
            url = url.adjusted(QUrl::RemoveFilename);
            url.setPath(url.path() + name);

            bool isExtInt;
            ext.toInt(&isExtInt, 10);

            if (extPos < 1 || ext.isEmpty() || (ext != "crc" && !isExtInt)) {
                if (windowsStyle) {
                    PaneroMessage::error(nullptr, i18n("Not a split file: %1.", url.toDisplayString(QUrl::PreferLocalFile)));
                    return;
                }
                unixStyle = true;
            } else {

                if (ext != "crc")
                    windowsStyle = true;

                if (baseURL.isEmpty())
                    baseURL = url;
                else if (baseURL != url) {
                    PaneroMessage::error(nullptr, i18n("Mark only one of the split files."));
                    return;
                }
            }
        }

        if (unixStyle) {
            bool error = true;

            do {
                const QString& shortName   = it;
                QChar   lastChar  = shortName.at(shortName.length() - 1);

                if (lastChar.isLetter()) {
                    char fillLetter = (lastChar.toUpper() == lastChar) ? 'A' : 'a';

                    if (commonName.isNull()) {
                        commonLength = shortName.length();
                        commonName = shortName;

                        while (commonName.length()) {
                            QString shorter  = commonName.left(commonName.length() - 1);
                            QString testFile = shorter.leftJustified(commonLength, fillLetter);

                            if (ACTIVE_FUNC->files()->getFileItem(testFile) == nullptr)
                                break;
                            else {
                                commonName = shorter;
                                baseURL = ACTIVE_PANEL->virtualPath().adjusted(QUrl::StripTrailingSlash);
                                baseURL.setPath(baseURL.path() + '/' + (testFile));
                            }
                        }

                        error = (commonName == shortName);
                    } else if (commonLength == shortName.length() && shortName.startsWith(commonName))
                        error = false;
                }
            } while (false);

            if (error) {
                PaneroMessage::error(nullptr, i18n("Not a split file: %1.", url.toDisplayString(QUrl::PreferLocalFile)));
                return;
            }
        }
    }

    // Panero (D-059 P5): the folder pop-up; one-panel mode suggests this folder (D-024)
    const bool onePanel = MAIN_VIEW->isOnePanel();
    QList<QUrl> visited;
    if (onePanel)
        visited << ACTIVE_PANEL->otherPanel()->virtualPath();
    QUrl dest = PaneroCopyPopup::askFolder(MAIN_VIEW, i18n("Combine “%1.*”", baseURL.fileName()), i18n("Combine"),
                                           QIcon::fromTheme(QStringLiteral("kr_combine"), QIcon::fromTheme(QStringLiteral("merge"))),
                                           QStringLiteral("combine"),
                                           onePanel ? ACTIVE_PANEL->virtualPath() : ACTIVE_PANEL->otherPanel()->virtualPath(),
                                           ACTIVE_PANEL->virtualPath(), visited);
    if (dest.isEmpty()) return ;   // the user canceled

    bool combineToOtherPanel = (dest.matches(ACTIVE_PANEL->otherPanel()->virtualPath(), QUrl::StripTrailingSlash));

    Combiner combine(MAIN_VIEW, baseURL, dest, unixStyle);
    combine.combine();

    if (combineToOtherPanel)
        ACTIVE_PANEL->otherPanel()->func->refresh();
    else if (dest.matches(ACTIVE_PANEL->virtualPath(), QUrl::StripTrailingSlash))
        ACTIVE_FUNC->refresh();
}

void KrSlots::manageUseractions()
{
    ActionMan actionMan(MAIN_VIEW);
}

#ifdef SYNCHRONIZER_ENABLED
void KrSlots::slotSynchronizeDirs(QStringList selected)
{
    SynchronizerGUI *synchronizerDialog = new SynchronizerGUI(MAIN_VIEW, LEFT_PANEL->virtualPath(),
                                                              RIGHT_PANEL->virtualPath(), std::move(selected));
    synchronizerDialog->show(); // destroyed on close
}
#endif

void KrSlots::compareSetup()
{
    for (int i = 0; KrActions::compareArray[i] != nullptr; i++)
        if ((*KrActions::compareArray[i])->isChecked()) {
            KConfigGroup group(krConfig, "Private");
            group.writeEntry("Compare Mode", i);
            break;
        }
}

/** called by actions actExec* to choose the built-in command line mode  */
void KrSlots::execTypeSetup()
{
    for (int i = 0; KrActions::execTypeArray[i] != nullptr; i++)
        if ((*KrActions::execTypeArray[i])->isChecked()) {
            if (*KrActions::execTypeArray[i] == KrActions::actExecTerminalEmbedded) {
                // if commands are to be executed in the TE, it must be loaded
                MAIN_VIEW->terminalDock()->initialise();
            }
            KConfigGroup grp(krConfig,  "Private");
            grp.writeEntry("Command Execution Mode", i);
            break;
        }
}

void KrSlots::slotDiskUsage()
{
    // Panero: What Takes Space over the other panel (FM-6), not the Disk Usage window
    PaneroSpaceController::openFor(ACTIVE_PANEL);
}

void KrSlots::applicationStateChanged()
{
    if (MAIN_VIEW == nullptr) {  /* CRASH FIX: it's possible that the method is called after destroying the main view */
        return;
    }
    if(qApp->applicationState() == Qt::ApplicationActive ||
       qApp->applicationState() == Qt::ApplicationInactive) {
        LEFT_PANEL->panelVisible();
        RIGHT_PANEL->panelVisible();
    } else {
        LEFT_PANEL->panelHidden();
        RIGHT_PANEL->panelHidden();
    }
}

void KrSlots::emptyTrash()
{
    KrTrashHandler::emptyTrash();
}

#define OPEN_ID        100001
#define EMPTY_TRASH_ID 100002

void KrSlots::trashPopupMenu()
{
    QMenu trashMenu(krApp);
    QAction * act = trashMenu.addAction(Icon("document-open"), PANERO_TEXT(i18n("Open trash bin"), i18n("Open Recycle Bin")));
    act->setData(QVariant(OPEN_ID));
    act = trashMenu.addAction(Icon("trash-empty"), PANERO_TEXT(i18n("Empty trash bin"), i18n("Empty Recycle Bin")));
    act->setData(QVariant(EMPTY_TRASH_ID));

    int result = -1;
    QAction *res = trashMenu.exec(QCursor::pos());
    if (res && res->data().canConvert<int> ())
        result = res->data().toInt();

    if (result == OPEN_ID) {
        ACTIVE_FUNC->openUrl(QUrl(QStringLiteral("trash:/")));
    } else if (result == EMPTY_TRASH_ID) {
        KrTrashHandler::emptyTrash();
    }
}

void KrSlots::addBookmark()
{
    // Panero: "Add Bookmark" (Ctrl+B) pins the folder in the Pinned list (D-022)
    if (PaneroNavigationDock *dock = PaneroNavigationDock::instance()) {
        const QUrl url = ACTIVE_PANEL->virtualPath();
        const QString name = url.toDisplayString(QUrl::PreferLocalFile | QUrl::StripTrailingSlash);
        if (dock->pinUrl(url))
            krApp->statusBarUpdate(i18n("Pinned: %1", name));
        else
            krApp->statusBarUpdate(i18n("Already pinned: %1", name));
        return;
    }
    krBookMan->bookmarkCurrent(ACTIVE_PANEL->virtualPath());
}

void KrSlots::cmdlinePopup()
{
    if (MAIN_VIEW->cmdLine()->isHidden())
        KrActions::actToggleCmdline->trigger();
    MAIN_VIEW->cmdLine()->setFocus();
    MAIN_VIEW->cmdLine()->popup();
}


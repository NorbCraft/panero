/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerodefaultfilemanager.h"

#include "paneroappimage.h"
#include "krglobal.h"
#include "krusader.h"
#include "krusaderview.h"
#include "paneroviewercontroller.h"
#include "panelmanager.h"
#include "GUI/panerodrivefilter.h"
#include "Panel/krpanel.h"
#include "Panel/listpanel.h"
#include "Panel/panelfunc.h"
#include "Panel/PanelView/krview.h"
#include "Panel/PanelView/krviewitem.h"
#include "Tools/panerowindowfront.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDBusConnection>
#include <QHash>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QWindow>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>
#include <KIOWidgets/KPropertiesDialog>
#include <KService/KApplicationTrader>
#include <KService/KService>
#include <KWindowSystem/KStartupInfo>
#include <KWindowSystem/KUserTimestamp>
#include <KWindowSystem/KWindowSystem>
#include <KWindowSystem/KX11Extras>

#include <memory>

#include <unistd.h>

namespace
{
const QString FolderType = QStringLiteral("inode/directory");
const QString BusName = QStringLiteral("org.freedesktop.FileManager1");
const QString ObjectPath = QStringLiteral("/org/freedesktop/FileManager1");
const QString Interface = QStringLiteral("org.freedesktop.FileManager1");
/// the first line of Panero's activation file: only a file with it is changed or removed
const QString Marker = QStringLiteral("# Written by Panero: Settings > Desktop Integration > Default file manager");
const char *const Group = "Panero Integration";
const char *const EnabledKey = "Default File Manager";
/// the folder entry of ~/.config/mimeapps.list before Panero's ("" = there was none)
const char *const PreviousKey = "Previous Folder Handler";
const char *const DefaultsGroup = "Default Applications";
const char *const AddedGroup = "Added Associations";

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

/// The launcher the desktop starts for folders. The AppImage's own launcher is inside
/// its mount, which the desktop does not see: from an AppImage Panero writes a hidden
/// one of its own (removed with the switch), apart from the .deb's.
QString desktopId()
{
    return PaneroAppImage::isAppImage() ? QStringLiteral(PANERO_APP_ID "-appimage.desktop") : QStringLiteral(PANERO_APP_ID ".desktop");
}

QString appImageLauncherFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + QLatin1Char('/') + desktopId();
}

/// the user's own list (no system lists merged in: only this file is changed)
QString mimeAppsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/mimeapps.list");
}

QString activationFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/dbus-1/services/org.freedesktop.FileManager1.service");
}

bool isOurActivationFile()
{
    QFile file(activationFile());
    return file.open(QIODevice::ReadOnly) && file.readLine().trimmed() == Marker.toUtf8();
}

/// the Exec line of the system's FileManager1 service (Files): started instead when
/// Panero is no longer installed
QString systemExec()
{
    const QStringList files = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation,
                                                        QStringLiteral("dbus-1/services/org.freedesktop.FileManager1.service"));
    for (const QString &path : files) {
        if (QFileInfo(path).absoluteFilePath() == QFileInfo(activationFile()).absoluteFilePath())
            continue;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        while (!file.atEnd()) {
            const QString line = QString::fromUtf8(file.readLine()).trimmed();
            if (line.startsWith(QLatin1String("Exec=")))
                return line.mid(5);
        }
    }
    return {};
}

/// the program to start: the AppImage itself, or this executable
QString program()
{
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    return appImage.isEmpty() ? QCoreApplication::applicationFilePath() : appImage;
}

/// one argument for the Exec line of a .desktop file (quoting and escaping as the
/// Desktop Entry Specification asks)
QString desktopExecArgument(QString text)
{
    text.replace(QLatin1Char('%'), QLatin1String("%%"));
    static const QRegularExpression plain(QStringLiteral("^[A-Za-z0-9/._+-]+$"));
    if (plain.match(text).hasMatch())
        return text;
    text.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    text.replace(QLatin1Char('"'), QLatin1String("\\\""));
    text.replace(QLatin1Char('`'), QLatin1String("\\`"));
    text.replace(QLatin1Char('$'), QLatin1String("\\$"));
    // the value itself is a string: each backslash is written twice
    text.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    return QLatin1Char('"') + text + QLatin1Char('"');
}

/// Writes or removes the AppImage's hidden launcher for folders. Error text, empty when done.
QString syncAppImageLauncher(bool on)
{
    if (!PaneroAppImage::isAppImage())
        return {};
    const QString path = appImageLauncherFile();
    QFile current(path);
    const bool ours = current.open(QIODevice::ReadOnly) && current.readLine().trimmed() == Marker.toUtf8();
    current.close();
    if (!on) {
        if (ours)
            QFile::remove(path);
        return {};
    }
    if (QFileInfo::exists(path) && !ours)
        return i18n("%1 exists and was not written by Panero. Panero did not change it.", path);
    const QByteArray content = (Marker + QStringLiteral("\n[Desktop Entry]\nType=Application\nName=Panero\nExec=")
                                + desktopExecArgument(program()) + QStringLiteral(" %U\nIcon=") + QStringLiteral(PANERO_APP_ID)
                                + QStringLiteral("\nMimeType=") + FolderType + QStringLiteral(";\nNoDisplay=true\nStartupNotify=true\n"))
                                   .toUtf8();
    if (current.open(QIODevice::ReadOnly) && current.readAll() == content)
        return {};
    current.close();
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size() || !file.commit())
        return i18n("Could not write %1.", path);
    return {};
}

/// one argument for the Exec line (D-Bus reads it like a shell)
QString quoted(QString text)
{
    text.replace(QLatin1Char('\''), QLatin1String("'\\''"));
    return QLatin1Char('\'') + text + QLatin1Char('\'');
}

QString activationContent()
{
    // Panero while it is installed, else the system's file manager: a removed Panero
    // does not leave "Show in folder" broken
    const QString fallback = systemExec();
    const QString script = fallback.isEmpty() ? QStringLiteral("[ -x \"$0\" ] && exec \"$0\"; exit 1")
                                              : QStringLiteral("[ -x \"$0\" ] && exec \"$0\"; exec \"$@\"");
    QString exec = QStringLiteral("/bin/sh -c ") + quoted(script) + QLatin1Char(' ') + quoted(program());
    if (!fallback.isEmpty())
        exec += QLatin1Char(' ') + fallback; // "$@"
    return Marker + QStringLiteral("\n[D-BUS Service]\nName=") + BusName + QStringLiteral("\nExec=") + exec + QLatin1Char('\n');
}

/// the bus reads its service folders again (a new folder is not watched before)
void reloadBus()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    const QDBusMessage reload = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
                                                               QStringLiteral("org.freedesktop.DBus"), QStringLiteral("ReloadConfig"));
    bus.call(reload, QDBus::NoBlock);
}

/// Writes or removes the activation file. Error text, empty when done.
QString syncActivationFile(bool on)
{
    const QString path = activationFile();
    if (!on) {
        if (QFileInfo::exists(path) && isOurActivationFile()) {
            QFile::remove(path);
            reloadBus();
        }
        return {};
    }
    if (QFileInfo::exists(path) && !isOurActivationFile())
        return i18n("Another program already answers “Show in folder” (%1). Panero did not change it.", path);
    const QByteArray content = activationContent().toUtf8();
    QFile current(path);
    if (current.open(QIODevice::ReadOnly) && current.readAll() == content)
        return {};
    current.close();
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size() || !file.commit())
        return i18n("Could not write %1.", path);
    reloadBus();
    return {};
}

/// Panero holds the bus name while the switch is on (after Files, if that runs now).
void syncBusName(bool on)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface())
        return;
    if (on) {
        const QDBusReply<QDBusConnectionInterface::RegisterServiceReply> reply =
            bus.interface()->registerService(BusName, QDBusConnectionInterface::QueueService, QDBusConnectionInterface::AllowReplacement);
        if (tracing())
            fprintf(stderr, "ui: filemanager1 %s\n",
                    !reply.isValid()                                               ? "error"
                        : reply.value() == QDBusConnectionInterface::ServiceRegistered ? "owner"
                        : reply.value() == QDBusConnectionInterface::ServiceQueued     ? "queued"
                                                                                       : "refused");
    } else {
        bus.interface()->unregisterService(BusName);
        if (tracing())
            fprintf(stderr, "ui: filemanager1 off\n");
    }
}

// ---- showing what other applications ask for

void raiseMainWindow(const QString &startupId)
{
    QWidget *window = krMainWindow;
    if (!window)
        return;
    const bool x11 = QGuiApplication::platformName() == QLatin1String("xcb");
    // the token lets the window through focus-stealing prevention: the answer to a click
    if (x11 && !startupId.isEmpty() && window->windowHandle())
        KStartupInfo::setNewStartupId(window->windowHandle(), startupId.toUtf8()); // ends the launch feedback
    if (x11) {
        // dev.4 (owner): GNOME refuses to raise or activate a window whose last input is
        // older than the active window's and shows "Panero is ready" instead; callers
        // often send no startup id. Another application asked to show the folder (the
        // user's click there), so Panero takes the current X time as its user time first
        // (GNOME then lets the raise through) and asks to be activated as a task bar does.
        KUserTimestamp::updateUserTimestamp();
        KWindowSystem::setUserTime(window->winId(), long(KUserTimestamp::userTimestamp()));
    }
    if (x11) {
        window->setWindowState(window->windowState() & ~Qt::WindowMinimized);
        window->show();
        window->raise();
        KX11Extras::forceActiveWindow(window->winId(), long(KUserTimestamp::userTimestamp()));
    } else {
        PaneroWindowFront::bring(window, startupId);
    }
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: filemanager1 raise %s\n", x11 ? "x11-force" : "activate");
}

QUrl toUrl(const QString &text)
{
    return PaneroDriveFilter::urlFromDesktop(text, QDir::currentPath(), QStringLiteral("/run/user/%1/gvfs").arg(getuid()));
}

/// Puts the cursor on the first of @p items as soon as @p panel lists it (tried for a few
/// seconds) and marks them when they are several.
void selectWhenListed(QPointer<ListPanel> panel, const QList<QUrl> &items, int attempts)
{
    if (!panel)
        return;
    KrViewItem *first = panel->view->findItemByUrl(items.first());
    // (one that is gone meanwhile: the others are shown all the same)
    for (int i = 1; !first && attempts <= 0 && i < items.size(); ++i)
        first = panel->view->findItemByUrl(items.at(i));
    if (first) {
        panel->view->setCurrentKrViewItem(first);
        if (items.size() > 1)
            panel->view->setSelectionUrls(items);
        panel->view->widget()->setFocus();
        if (tracing()) {
            fprintf(stderr, "ui: filemanager1 current=%s\n", qPrintable(first->name()));
            fprintf(stderr, "ui: filemanager1 marked %u\n", panel->view->numSelected());
        }
        return;
    }
    if (attempts > 0)
        QTimer::singleShot(100, panel, [panel, items, attempts]() { selectWhenListed(panel, items, attempts - 1); });
}

/// @p folder in a tab (one that shows it already, or a new one in the active panel);
/// @p names: the items to show in it, the cursor on the first one
void showFolder(const QUrl &folder, const QStringList &names)
{
    if (!MAIN_VIEW)
        return;
    PanelManager *manager = ACTIVE_MNG;
    int tab = manager->findTab(folder);
    if (tab < 0 && (tab = OTHER_MNG->findTab(folder)) >= 0)
        manager = OTHER_MNG;
    if (tab >= 0)
        manager->setActiveTab(tab);
    else
        manager->slotNewTab(folder);
    ListPanel *panel = manager->currentPanel()->gui;
    panel->slotFocusOnMe();
    if (tracing())
        fprintf(stderr, "ui: filemanager1 folder=%s tab=%s current=%s\n", qPrintable(folder.toDisplayString(QUrl::PreferLocalFile)),
                tab >= 0 ? "open" : "new", qPrintable(names.value(0)));
    if (names.isEmpty())
        return;
    // the cursor on the item once the folder is listed (a new tab reads it after this
    // call; an open tab may not list a file that came later: it is read again)
    QList<QUrl> items;
    bool missing = false;
    for (const QString &name : names) {
        QUrl item = folder;
        item.setPath(QDir::cleanPath(folder.path() + QLatin1Char('/') + name));
        missing = missing || !panel->view->findItemByUrl(item);
        items << item;
    }
    if (tab >= 0 && missing)
        panel->func->refresh();
    selectWhenListed(panel, items, 50);
}

/// The folders of @p items, each opened once, with all its items (review 4-12, 4-13)
void showItems(const QList<QUrl> &items)
{
    QList<QUrl> folders;
    QHash<QUrl, QStringList> names;
    for (const QUrl &item : items) {
        const QUrl url = item.adjusted(QUrl::StripTrailingSlash);
        const QUrl folder = url.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
        if (!names.contains(folder))
            folders << folder;
        names[folder] << url.fileName();
    }
    for (const QUrl &folder : qAsConst(folders))
        showFolder(folder, names.value(folder));
}
} // namespace

// ---------------------------------------------------------------------------------

void PaneroFileManager1::ShowFolders(const QStringList &uris, const QString &startupId)
{
    if (tracing())
        fprintf(stderr, "ui: filemanager1 ShowFolders %d\n", int(uris.size()));
    for (const QString &uri : uris)
        showFolder(toUrl(uri), QStringList());
    raiseMainWindow(startupId);
}

void PaneroFileManager1::ShowItems(const QStringList &uris, const QString &startupId)
{
    if (tracing())
        fprintf(stderr, "ui: filemanager1 ShowItems %d\n", int(uris.size()));
    QList<QUrl> items;
    for (const QString &uri : uris)
        items << toUrl(uri);
    showItems(items);
    raiseMainWindow(startupId);
}

void PaneroFileManager1::ShowItemProperties(const QStringList &uris, const QString &startupId)
{
    if (tracing())
        fprintf(stderr, "ui: filemanager1 ShowItemProperties %d\n", int(uris.size()));
    QList<QUrl> urls;
    for (const QString &uri : uris)
        urls << toUrl(uri);
    if (urls.isEmpty())
        return;
    raiseMainWindow(startupId);
    auto *dialog = new KPropertiesDialog(urls, krMainWindow);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->show();
}

// ---------------------------------------------------------------------------------

bool PaneroDefaultFileManager::isEnabled()
{
    if (!KConfigGroup(KSharedConfig::openConfig(), Group).readEntry(EnabledKey, false))
        return false;
    // Another file manager chosen in the desktop's settings meanwhile: the switch is off, and
    // "Show in folder" goes there as well. The AppImage's and the package's launcher are both Panero.
    KConfig mimeApps(mimeAppsFile(), KConfig::SimpleConfig);
    const QString entry = KConfigGroup(&mimeApps, DefaultsGroup).readEntry(FolderType, QString()).section(QLatin1Char(';'), 0, 0);
    return entry == QLatin1String(PANERO_APP_ID ".desktop") || entry == QLatin1String(PANERO_APP_ID "-appimage.desktop");
}

QString PaneroDefaultFileManager::otherFileManagerName()
{
    const KConfigGroup group(KSharedConfig::openConfig(), Group);
    const QString previous = group.readEntry(PreviousKey, QString()).section(QLatin1Char(';'), 0, 0);
    KService::Ptr service = previous.isEmpty() ? KService::Ptr() : KService::serviceByStorageId(previous);
    if (!service) {
        // the desktop's own choice (the system's lists), as before Panero's entry
        const KService::List services = KApplicationTrader::queryByMimeType(FolderType);
        for (const KService::Ptr &candidate : services) {
            if (candidate->storageId() != desktopId() && candidate->categories().contains(QLatin1String("FileManager"))) {
                service = candidate;
                break;
            }
        }
    }
    return service ? service->name() : QString();
}

QString PaneroDefaultFileManager::setEnabled(bool on)
{
    KConfigGroup group(KSharedConfig::openConfig(), Group);
    KConfig mimeApps(mimeAppsFile(), KConfig::SimpleConfig);
    KConfigGroup defaults(&mimeApps, DefaultsGroup);
    const QString entry = defaults.readEntry(FolderType, QString());
    const bool ours = entry.section(QLatin1Char(';'), 0, 0) == desktopId();
    if (on) {
        const QString launcherError = syncAppImageLauncher(true);
        if (!launcherError.isEmpty())
            return launcherError;
        if (!PaneroAppImage::isAppImage() && !KService::serviceByStorageId(desktopId()))
            return i18n("Panero's launcher (%1) is not installed, so the desktop cannot start Panero for folders.", desktopId());
        if (!ours)
            group.writeEntry(PreviousKey, entry);
        defaults.writeEntry(FolderType, desktopId());
        // listed as an application for folders too, as the specification asks
        KConfigGroup added(&mimeApps, AddedGroup);
        QStringList apps = added.readEntry(FolderType, QString()).split(QLatin1Char(';'), Qt::SkipEmptyParts);
        if (!apps.contains(desktopId())) {
            apps.prepend(desktopId());
            added.writeEntry(FolderType, apps.join(QLatin1Char(';')) + QLatin1Char(';'));
        }
    } else {
        if (ours) {
            const QString previous = group.readEntry(PreviousKey, QString());
            if (previous.isEmpty())
                defaults.deleteEntry(FolderType); // the desktop's own choice again
            else
                defaults.writeEntry(FolderType, previous);
        }
        KConfigGroup added(&mimeApps, AddedGroup);
        QStringList apps = added.readEntry(FolderType, QString()).split(QLatin1Char(';'), Qt::SkipEmptyParts);
        if (apps.removeAll(desktopId()) > 0) {
            if (apps.isEmpty())
                added.deleteEntry(FolderType);
            else
                added.writeEntry(FolderType, apps.join(QLatin1Char(';')) + QLatin1Char(';'));
        }
    }
    if (!mimeApps.sync())
        return i18n("Could not write %1.", mimeAppsFile());
    if (!on)
        syncAppImageLauncher(false);
    const QString error = syncActivationFile(on);
    if (!error.isEmpty() && on) {
        // undo the folder entry: all or nothing
        setEnabled(false);
        return error;
    }
    group.writeEntry(EnabledKey, on);
    group.sync();
    syncBusName(on);
    if (tracing())
        fprintf(stderr, "ui: default file manager %s\n", on ? "on" : "off");
    return error;
}

void PaneroDefaultFileManager::startService()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    static PaneroFileManager1 *object = nullptr;
    if (!object) {
        object = new PaneroFileManager1(QCoreApplication::instance());
        if (!bus.registerObject(ObjectPath, object, QDBusConnection::ExportAllSlots))
            qWarning() << "Could not register" << ObjectPath << bus.lastError();
    }
    const bool on = isEnabled();
    // a moved AppImage or an updated path: the activation file (and the AppImage's
    // launcher) follow; off: a file left from before is removed
    const QString launcherError = syncAppImageLauncher(on);
    if (!launcherError.isEmpty())
        qWarning().noquote() << launcherError;
    const QString error = syncActivationFile(on);
    if (!error.isEmpty())
        qWarning().noquote() << error;
    if (on)
        syncBusName(true);
    // Closing takes a moment (settings, drives): a "Show in folder" from another program in
    // that time starts a new Panero instead of asking the one that no longer answers
    static bool leaves = false;
    if (!leaves) {
        leaves = true;
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, []() {
            QDBusConnectionInterface *names = QDBusConnection::sessionBus().interface();
            if (names) {
                names->unregisterService(BusName);
                names->unregisterService(QStringLiteral(PANERO_APP_ID));
            }
        });
    }
}

void PaneroDefaultFileManager::show(const PaneroInstance::Launch &launch)
{
    if (launch.background || !MAIN_VIEW)
        return;
    if (!launch.left.isEmpty())
        LEFT_MNG->newTabs(launch.left);
    if (!launch.right.isEmpty())
        RIGHT_MNG->newTabs(launch.right);
    if (launch.fromTool && !launch.items.isEmpty()) {
        PaneroViewerController::reveal(launch.items.first(), QSet<QString>(launch.marks.constBegin(), launch.marks.constEnd()),
                                       PaneroViewerController::Where::NewTab);
    } else {
        QList<QUrl> files;
        for (const QString &item : launch.items) {
            const QUrl url = toUrl(item);
            // (a file on a server cannot be told from a folder without asking it)
            if (!url.isLocalFile() || !QFileInfo(url.toLocalFile()).isFile())
                showFolder(url, QStringList());
            else
                files << url;
        }
        showItems(files);
    }
    raiseMainWindow(launch.token);
}


/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerodefaultfilemanager.h"

#include "paneroappimage.h"
#include "paneroshowfolders.h"
#include "krglobal.h"
#include "krusader.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>
#include <KIOWidgets/KPropertiesDialog>
#include <KService/KApplicationTrader>
#include <KService/KService>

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
} // namespace

// ---------------------------------------------------------------------------------

void PaneroFileManager1::ShowFolders(const QStringList &uris, const QString &startupId)
{
    if (tracing())
        fprintf(stderr, "ui: filemanager1 ShowFolders %d\n", int(uris.size()));
    for (const QString &uri : uris)
        PaneroShowFolders::folder(PaneroShowFolders::toUrl(uri));
    PaneroShowFolders::raise(startupId);
}

void PaneroFileManager1::ShowItems(const QStringList &uris, const QString &startupId)
{
    if (tracing())
        fprintf(stderr, "ui: filemanager1 ShowItems %d\n", int(uris.size()));
    QList<QUrl> items;
    for (const QString &uri : uris)
        items << PaneroShowFolders::toUrl(uri);
    PaneroShowFolders::items(items);
    PaneroShowFolders::raise(startupId);
}

void PaneroFileManager1::ShowItemProperties(const QStringList &uris, const QString &startupId)
{
    if (tracing())
        fprintf(stderr, "ui: filemanager1 ShowItemProperties %d\n", int(uris.size()));
    QList<QUrl> urls;
    for (const QString &uri : uris)
        urls << PaneroShowFolders::toUrl(uri);
    if (urls.isEmpty())
        return;
    PaneroShowFolders::raise(startupId);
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

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSETTINGSARCHIVE_H
#define PANEROSETTINGSARCHIVE_H

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

/**
 * Settings export / import (D-024): one .tar.gz with Panero's settings.
 *
 * Archive layout (the only names an import accepts):
 *   PANERO-SETTINGS.txt          what this file is (version, date)
 *   config/panerorc              <GenericConfigLocation>/panerorc
 *   kxmlgui5/panero/<name>.rc    <GenericDataLocation>/kxmlgui5/panero/ (toolbars, shortcuts)
 *   data/panero/<name>.xml       <GenericDataLocation>/panero/ top level (bookmarks, user actions)
 *
 * Never included: the cloud configuration and its keys (<config>/panero/cloud/,
 * rclone.conf) and offline copies of cloud files. Targets of an import are
 * computed from these fixed names, never taken from the archive.
 */
namespace PaneroSettingsArchive
{
struct Locations {
    QString configDir; ///< QStandardPaths::GenericConfigLocation
    QString dataDir;   ///< QStandardPaths::GenericDataLocation
};

/// The locations of this user (honours XDG_CONFIG_HOME / XDG_DATA_HOME and the test mode).
Locations defaultLocations();

struct Item {
    QString archiveName; ///< "config/panerorc"
    QString localPath;   ///< the file on this computer (export: source, import: target)
    qint64 size = 0;
};

extern const char *const ManifestName; ///< "PANERO-SETTINGS.txt"

/// True for a file name Panero writes into an export (see the layout above).
bool isAllowedFileName(const QString &archiveName);
/// True for the folders of that layout ("config", "kxmlgui5", "kxmlgui5/panero", "data", "data/panero").
bool isAllowedFolderName(const QString &archiveName);
/// The file on this computer for an allowed archive name; empty for any other name.
QString targetPath(const QString &archiveName, const Locations &locations);

/// The settings files that exist now, in archive order.
QVector<Item> collect(const Locations &locations);

/// Which entries of panerorc are no settings but a record of what the user did: recent
/// folders, files and servers, search words, the tabs' history, places in texts.
bool isPersonal(const QStringList &group, const QString &key);
/// panerorc without them.
QByteArray withoutPersonal(const QByteArray &panerorc);

enum class Lists { LeaveOut, Include };

/// Write an export (the manifest first, then the items).
bool writeArchive(const QString &archivePath, const QVector<Item> &items, const QString &version, Lists lists, QString *error);

struct Contents {
    QVector<Item> items; ///< the settings files (localPath = target on this computer)
    QString manifest;    ///< text of PANERO-SETTINGS.txt
};

/**
 * Open and check an export: a gzip-compressed tar with the manifest and only
 * the names of the layout above - no absolute paths, no "..", no links, no
 * other files or folders, sane sizes. Anything else rejects the whole file.
 */
bool readArchive(const QString &archivePath, const Locations &locations, Contents *contents, QString *error);

/// Write the files of a checked archive below stageDir (stageDir/<archiveName>).
bool stage(const QString &archivePath, const Contents &contents, const QString &stageDir, QString *error);

/**
 * The last step, for /bin/sh, when Panero has ended:
 *   sh -c importScript() panero-settings-import PID PROGRAM STAGE (NAME TARGET)...
 * waits for PID, keeps each present file as TARGET.before-import (-2, -3 ... : an older one
 * is never replaced), puts the new one in its place in one step and starts PROGRAM. A file
 * that could not be written stays as it was. Leaves STAGE/applied, or STAGE/failed with
 * the names of those files.
 */
const char *importScript();

/// The same without a shell (Windows): each file (name in the stage, target) goes to its
/// place, with the same marks at the end. Panero is not running, or does not have its
/// settings yet (PaneroRestart).
void putInPlace(const QString &stageDir, const QVector<QPair<QString, QString>> &files);
}

#endif // PANEROSETTINGSARCHIVE_H

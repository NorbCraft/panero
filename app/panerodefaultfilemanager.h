/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERODEFAULTFILEMANAGER_H
#define PANERODEFAULTFILEMANAGER_H

#include "paneroinstance.h"

#include <QObject>
#include <QString>
#include <QStringList>

/**
 * The freedesktop.org file manager interface (org.freedesktop.FileManager1): what a
 * browser, a mail program or the desktop calls for "Show in folder". Panero answers
 * it while it is the default file manager (D-048 F1 step 1): a folder opens in a tab
 * (an open tab with it is reused), a file is the current item in its folder.
 */
class PaneroFileManager1 : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.FileManager1")
public:
    explicit PaneroFileManager1(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

public Q_SLOTS:
    void ShowFolders(const QStringList &uris, const QString &startupId);
    void ShowItems(const QStringList &uris, const QString &startupId);
    void ShowItemProperties(const QStringList &uris, const QString &startupId);
};

/**
 * Panero as the default file manager (D-048 F1 step 1), a switch in Settings ›
 * Desktop Integration that can be turned off again. On, it:
 *  - makes Panero the application for folders (inode/directory) in the user's
 *    ~/.config/mimeapps.list, remembering the entry that was there;
 *  - answers org.freedesktop.FileManager1 while it runs, and a D-Bus activation
 *    file in ~/.local/share/dbus-1/services starts it when it does not (or the
 *    system's file manager when Panero is no longer installed).
 * Off, it puts the folder entry back and removes the activation file. Nothing is
 * changed outside the user's own configuration.
 */
namespace PaneroDefaultFileManager
{
/// The switch (Settings › Desktop Integration): turned on, and folders still open in Panero
/// (~/.config/mimeapps.list): another file manager chosen in the desktop's settings turns it off.
bool isEnabled();
/// Turns it on or off. Returns an error to show; empty when done.
QString setEnabled(bool on);
/// The application that opens folders when Panero does not ("Files"); empty if unknown.
QString otherFileManagerName();
/// Main window ready: offers FileManager1 when the switch is on.
void startService();
/// What another start of Panero handed over: its folders in tabs, files in their folders,
/// and the window to the front.
void show(const PaneroInstance::Launch &launch);
}

#endif // PANERODEFAULTFILEMANAGER_H

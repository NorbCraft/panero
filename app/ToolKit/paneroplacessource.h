/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPLACESSOURCE_H
#define PANEROPLACESSOURCE_H

#include <QIcon>
#include <QList>
#include <QString>

#include <functional>

class QObject;

/// A place in the file chooser's sidebar: a folder or file used lately, a cloud
/// drive, a disk, a phone.
struct PaneroPlace {
    QString id; ///< for open() and cancel()
    QString label;
    QString path; ///< empty while it is not connected or mounted: open() gets it
    QIcon icon;
    QString toolTip;
    bool folder = true; ///< Recent lists files too
};

/**
 * The places of the main window's sidebar for Panero's file chooser: Recent, Cloud
 * and Devices. The chooser is part of the tool kit, which each tool's plugin has its
 * own copy of; the lists and the connecting are the program's (PaneroProgramPlaces),
 * reached through the application object. Without a source the chooser shows the
 * pinned folders and the folder tree.
 */
class PaneroPlacesSource
{
public:
    virtual ~PaneroPlacesSource();

    /// The program's source; null when it has none.
    static PaneroPlacesSource *instance();
    static void setInstance(PaneroPlacesSource *source);

    virtual QList<PaneroPlace> recent() const = 0;
    virtual QList<PaneroPlace> cloud() const = 0;
    virtual QList<PaneroPlace> devices() const = 0;
    /// The sections the user hid in the sidebar stay hidden here.
    virtual bool showsRecent() const = 0;
    virtual bool showsCloud() const = 0;

    /// False for a folder on a cloud drive that is not connected (nothing is looked at
    /// on the drive): open() with folderId() connects it.
    virtual bool isReady(const QString &path) const = 0;
    static QString folderId(const QString &path) { return QStringLiteral("folder:") + path; }

    /// Connects a cloud drive, mounts a disk, opens a phone. @p done runs once in the
    /// GUI thread (not when @p context is gone): the local folder, or what went wrong.
    virtual void open(const QString &id, QObject *context, const std::function<void(const QString &path, const QString &error)> &done) = 0;
    /// Gives up an open() that is still going on; its @p done is not called.
    virtual void cancel(const QString &id) = 0;
    /// @p changed runs whenever one of the lists changed, until @p context is gone.
    virtual void onChanged(QObject *context, const std::function<void()> &changed) = 0;
};

#endif // PANEROPLACESSOURCE_H

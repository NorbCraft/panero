/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCLOUDSERVICE_H
#define PANEROCLOUDSERVICE_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

class QTimer;
class QWidget;

/**
 * Cloud drives for Panero's dialogs in other processes (D-069): the Open and Save
 * dialogs of other programs (panero --portal-chooser) and tools that run without the
 * main window. A drive stays connected only while its rclone runs, and that belongs to
 * Panero's main window; so the dialog asks it to connect the drive, over the session
 * bus: name PANERO_APP_ID.Cloud, object /Cloud. The bus starts Panero (minimised) when
 * it does not run. Nothing secret passes here: a drive's id, its folder, an error text.
 */
class PaneroCloudService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", PANERO_APP_ID ".Cloud")
public:
    /// The names and the folders of the drives as other processes can know them: from
    /// Panero's settings and the mount table, without rclone, the keyring or the drive.
    struct Drive {
        QString id; ///< PaneroCloud::Entry::id
        QString label;
        QString type; ///< rclone's backend ("onedrive")
        QString path; ///< its mount folder, connected or not
        bool connected = false;
    };
    static QList<Drive> knownDrives();

    static QString busName();
    static QString objectPath();

    /// Offers the service for the main window @p window; false when another Panero has it.
    static bool start(QWidget *window);

public slots:
    /// Connects the drive; connected() or failed() follows (also when it was connected already).
    Q_SCRIPTABLE void connectDrive(const QString &id);
    Q_SCRIPTABLE void cancelDrive(const QString &id);

signals:
    Q_SCRIPTABLE void driveConnected(const QString &id, const QString &path);
    Q_SCRIPTABLE void driveFailed(const QString &id, const QString &message);

private:
    explicit PaneroCloudService(QWidget *window);
    void begin(const QString &id);
    /// Writes the drives down for knownDrives().
    static void remember();

    QPointer<QWidget> m_window;
    QHash<QString, QTimer *> m_waiting; ///< asked before the list of drives was read
};

#endif // PANEROCLOUDSERVICE_H

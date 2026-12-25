/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPROGRAMPLACES_H
#define PANEROPROGRAMPLACES_H

#include "ToolKit/paneroplacessource.h"

#include <QHash>
#include <QObject>
#include <QPointer>

class QTimer;

/**
 * The file chooser's Recent, Cloud and Devices (PaneroPlacesSource): the main window's
 * own lists. The chooser also runs without the main window, in another process (other
 * programs' dialogs, a tool on its own). Cloud drives are then connected by the running
 * Panero over the session bus (PaneroCloudService), which starts Panero minimised when
 * it does not run.
 */
class PaneroProgramPlaces : public QObject, public PaneroPlacesSource
{
    Q_OBJECT
public:
    /// For the whole program; @p mainWindow: this process shows Panero's main window
    /// (or will), so the cloud drives are its own.
    static void install(bool mainWindow);

    QList<PaneroPlace> recent() const override;
    QList<PaneroPlace> cloud() const override;
    QList<PaneroPlace> devices() const override;
    bool showsRecent() const override;
    bool showsCloud() const override;
    bool isReady(const QString &path) const override;
    void open(const QString &id, QObject *context, const std::function<void(const QString &, const QString &)> &done) override;
    void cancel(const QString &id) override;
    void onChanged(QObject *context, const std::function<void()> &changed) override;

signals:
    void changed();

private slots:
    void driveConnected(const QString &drive, const QString &path);
    void driveFailed(const QString &drive, const QString &message);

private:
    PaneroProgramPlaces();
    struct Opening {
        QPointer<QObject> context;
        std::function<void(const QString &, const QString &)> done;
        QString drive; ///< the cloud drive
        QString path; ///< the folder wanted on it; empty: its top folder
        QTimer *limit = nullptr;
    };
    void answer(const QString &id, const QString &path, const QString &error);
    void openCloud(const QString &id);
    void askPanero(const QString &id, bool mayStart);
    void startPanero(const QString &id);
    void openDevice(const QString &id, const QString &device);

    QHash<QString, Opening> m_openings;
    bool m_listening = false; ///< to the running Panero's answers
};

#endif // PANEROPROGRAMPLACES_H

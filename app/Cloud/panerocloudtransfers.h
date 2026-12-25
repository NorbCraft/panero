/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#ifndef PANEROCLOUDTRANSFERS_H
#define PANEROCLOUDTRANSFERS_H

#include "../JobMan/paneroactivity.h"

#include <QList>
#include <QString>
#include <functional>
#include <utility>

/**
 * The cloud drives in the Activity (D-046 C1, D-048): each mounted drive's
 * uploads (rclone's write-back queue), downloads (files opened in Panero, the
 * viewer or Quick View) and "Make Available Offline" copies, its status, and the
 * finished transfers in the history. Asks each drive's private remote control
 * every 5 seconds, every second while the Activity is on screen. Folders kept on this device
 * (PaneroOffline) count too: one that waits for an answer is the drive's state. A drive
 * that is not connected but has files waiting for upload is connected in the background.
 */
namespace PaneroCloudTransfers
{
enum State { Scanning, WaitingUpload, Uploading, Retrying, Uploaded, WaitingDownload, Downloading, AvailableOffline, Failed, Canceled };

struct Row {
    Row(QString label, State status, qint64 done, qint64 size, QString error)
        : name(std::move(label)), state(status), bytes(done), total(size), details(std::move(error)) {}
    QString name;
    State state;
    qint64 bytes;
    qint64 total;
    qint64 bytesPerSecond = 0;
    QString details;
    bool operator==(const Row &other) const;
};

/**
 * Where the drives' status, transfers and history go: the Activity (JobMan). Given
 * as functions so the cloud module (and its tests) do not link the job manager.
 */
struct Sink {
    std::function<void(const PaneroActivitySource &)> setSource;
    std::function<void(const QString &id)> removeSource;
    std::function<void(const QString &id, const QList<PaneroActivityTransfer> &)> setTransfers;
    std::function<void(const PaneroActivityEntry &)> record;
    std::function<bool()> watched; ///< the Activity is on screen: ask every second
    std::function<void(const QString &id)> showOffline; ///< Offline Files of a drive
    std::function<void(const QString &id)> solveOffline; ///< the first question of a drive's kept folders
};

/// Starts following the cloud drives (once, from the main window).
void start(const Sink &sink);
quint64 beginOffline(const QString &remote, std::function<void()> cancel);
void updateOffline(quint64 id, const QList<Row> &rows);
void endOffline(quint64 id, const Row &result);
}
#endif

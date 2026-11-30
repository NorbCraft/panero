/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/
#ifndef PANEROCLOUDTRANSFERS_H
#define PANEROCLOUDTRANSFERS_H

#include <QList>
#include <QString>
#include <functional>
#include <utility>

class QMenu;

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
    QString details;
    bool operator==(const Row &other) const;
};

void addToJobsMenu(QMenu *jobsMenu);
quint64 beginOffline(const QString &remote, std::function<void()> cancel);
void updateOffline(quint64 id, const QList<Row> &rows);
void endOffline(quint64 id, const Row &result);
}
#endif

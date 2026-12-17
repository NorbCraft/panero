/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMPORTSCAN_H
#define PANEROIMPORTSCAN_H

#include "paneroimportrules.h"

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVector>

namespace KIO
{
class Job;
class ListJob;
}
class KJob;

/// A photo or video on the device.
struct PaneroImportItem {
    QUrl url;
    QString name;
    qint64 size = 0;
    QDateTime modified; ///< the device's file date (phones: when the photo was taken)
    PaneroImportRules::Kind kind = PaneroImportRules::Kind::None;
    bool imported = false; ///< in the record, or the same name and size in its month folder
};

/**
 * Finds the photos and videos of a device (PH-2): its DCIM folder (at the
 * top, or one level down as a phone's "Internal shared storage/DCIM"),
 * listed through KIO (gvfs mounts, KIO's mtp:/, cards), then on a worker
 * which of them were imported before. Deletes nothing and writes nothing.
 */
class PaneroImportScan : public QObject
{
    Q_OBJECT
public:
    PaneroImportScan(const QUrl &device, const QString &destination, QObject *parent);
    ~PaneroImportScan() override;

    void start();
    QUrl device() const
    {
        return m_device;
    }
    /// Sorted by date, the newest first.
    const QVector<PaneroImportItem> &items() const
    {
        return m_items;
    }
    /// The listing and the look at what was imported are done.
    bool isFinished() const
    {
        return m_finished;
    }
    /// The device has a DCIM folder.
    bool hasCameraFolder() const
    {
        return !m_dcim.isEmpty();
    }

    /// Imported before: in the record, or the same name and size in
    /// @p destination's month folder of the file's date. Reads the disk: on a worker.
    static void markImported(QVector<PaneroImportItem> &items, const QString &destination);
    /// Pictures, or the home folder when there is none.
    static QString defaultDestination();

Q_SIGNALS:
    void finished();

private:
    void listed(KIO::Job *job, const QList<QUrl> &found);
    void listNext();
    void conclude();

    const QUrl m_device;
    const QString m_destination;
    QList<QUrl> m_dcim; ///< the camera folders found
    QList<QUrl> m_storages; ///< folders one level down still to look into
    QVector<PaneroImportItem> m_items;
    QPointer<KIO::ListJob> m_job;
    int m_listing = 0;
    bool m_finished = false;
};

#endif // PANEROIMPORTSCAN_H

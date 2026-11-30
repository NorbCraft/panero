/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGEMETADATA_H
#define PANEROIMAGEMETADATA_H

#include <QDateTime>
#include <QSize>
#include <QString>
#include <QVector>

namespace PaneroImageMetadata
{
struct Tag {
    QString key;
    QString label;
    QString value;
};

struct CaptureTime {
    QDateTime clockTime;
    QString fraction;
    QString offset;
    bool isValid() const { return clockTime.isValid(); }
};

struct Properties {
    QString format;
    QSize pixels;
    qint64 fileSize = -1;
    QDateTime modified;
    QDateTime created;
    CaptureTime capture;
    QVector<Tag> exif;
    QVector<Tag> iptc;
    QVector<Tag> xmp;
    QString profileName;
    QString profileSpace;
    bool hasProfile = false;
};

/// Run on a worker. Remote paths are read only for an explicitly loaded photo.
Properties read(const QString &path, bool allowSlowRead = false);
/// Camera clock ordering ignores the UTC offset. Fractions compare digit by digit.
int compareCaptureTime(const CaptureTime &left, const CaptureTime &right);
}

#endif // PANEROIMAGEMETADATA_H

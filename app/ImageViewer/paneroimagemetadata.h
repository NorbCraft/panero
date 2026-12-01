/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGEMETADATA_H
#define PANEROIMAGEMETADATA_H

#include <QDateTime>
#include <QMetaType>
#include <QSize>
#include <QString>
#include <QVector>

struct PaneroEditRecipe;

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
/// Worker-side directory scan. On slow paths, only returns an existing cache entry.
CaptureTime captureForListing(const QString &path, qint64 size, qint64 modifiedSeconds);
/// Camera clock ordering ignores the UTC offset. Fractions compare digit by digit.
int compareCaptureTime(const CaptureTime &left, const CaptureTime &right);
bool copyForEdit(const QString &original, const QString &output, const QSize &pixels);
bool writeProfile(const QString &path, const QByteArray &profile);
bool readRecipe(const QString &path, PaneroEditRecipe &recipe);
bool writeRecipe(const QString &path, const PaneroEditRecipe &recipe);
}

Q_DECLARE_METATYPE(PaneroImageMetadata::CaptureTime)

#endif // PANEROIMAGEMETADATA_H

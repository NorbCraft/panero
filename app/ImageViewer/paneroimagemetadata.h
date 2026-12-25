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
    /// Stars 0–5 (PH-7): XMP Rating, else the EXIF one; from the sidecar
    /// for formats that keep it there (ratingInSidecar()).
    int rating = 0;
};

/// What a folder listing shows of a photo.
struct ListingFacts {
    CaptureTime capture;
    int rating = 0;
};

/// Run on a worker. Remote paths are read only for an explicitly loaded photo.
Properties read(const QString &path, bool allowSlowRead = false);
/// Worker-side directory scan. On slow paths, only returns an existing cache entry.
CaptureTime captureForListing(const QString &path, qint64 size, qint64 modifiedSeconds);
/// The same scan with the rating as well.
ListingFacts factsForListing(const QString &path, qint64 size, qint64 modifiedSeconds);
/// Drops what was read of @p path, after Panero changed its metadata.
void forget(const QString &path);
/// The rating of @p path is kept in `path.xmp` next to it (as darktable and
/// digiKam do): RAW, HEIC, AVIF, GIF … Photos that hold XMP themselves
/// (JPEG, PNG, TIFF, WebP) keep it inside.
bool ratingInSidecar(const QString &path);
/// Sets XMP Rating in the photo @p path itself (a staged copy; see
/// PaneroImageRating), and the EXIF and Microsoft ratings when the photo
/// has them; 0 removes them.
bool writeRating(const QString &path, int stars);
/// The rating in the XMP sidecar @p xmpPath, or -1 without one.
int sidecarRating(const QString &xmpPath);
/// Sets the rating in the sidecar @p xmpPath, keeping what else it holds; a
/// sidecar left empty is removed.
bool writeSidecarRating(const QString &xmpPath, int stars);
/// Camera clock ordering ignores the UTC offset. Fractions compare digit by digit.
int compareCaptureTime(const CaptureTime &left, const CaptureTime &right);
bool copyForEdit(const QString &original, const QString &output, const QSize &pixels, bool removeLocation = false);
/// The EXIF Orientation (1–8) of @p path; 1 when it has none or cannot be read.
int orientation(const QString &path);
/// A numeric EXIF tag (for example "Exif.Image.PhotometricInterpretation"),
/// or @p fallback when it is missing or unreadable.
int exifNumber(const QString &path, const char *key, int fallback);
/// Sets the EXIF Orientation of @p path (and the XMP copy when there is one).
/// After the pixels were turned, @p pixels is their new size: the pixel
/// dimensions follow and the stale EXIF thumbnail is removed.
bool setOrientation(const QString &path, int orientation, const QSize &pixels = QSize());
/// The ICC profile stored in @p path, byte for byte; empty when there is none.
QByteArray profile(const QString &path);
bool writeProfile(const QString &path, const QByteArray &profile);
/// An edit as text, as it is stored beside a photo; false for a text that is none.
QByteArray recipeAsText(const PaneroEditRecipe &recipe);
bool recipeFromText(const QByteArray &text, PaneroEditRecipe &recipe);
/// The saved edit in @p path as it is written there; empty when there is none.
QByteArray recipeText(const QString &path);
bool readRecipe(const QString &path, PaneroEditRecipe &recipe);
bool writeRecipe(const QString &path, const PaneroEditRecipe &recipe);
}

Q_DECLARE_METATYPE(PaneroImageMetadata::CaptureTime)

#endif // PANEROIMAGEMETADATA_H

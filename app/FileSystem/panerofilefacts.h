/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFILEFACTS_H
#define PANEROFILEFACTS_H

#include <QString>

/**
 * The facts of a file for the panel's metadata columns (FM-5, TOOLS-SPEC
 * §5.5): a picture's or a video's dimensions, the duration of audio and
 * video, the pages of a PDF or an office document, the artist and album of
 * music and the camera of a photo. Read with KFileMetaData (its extractors:
 * Exiv2, FFmpeg, TagLib, Poppler, the office formats), metadata only, never
 * the text. Called in a worker; the caller leaves out cloud and network
 * paths. Kept in a cache by path, size and time.
 */
namespace PaneroFileFacts
{
struct Facts {
    int width = 0; ///< pixels
    int height = 0;
    double duration = 0; ///< seconds
    int pages = 0;
    QString artist;
    QString album;
    QString camera; ///< "Canon EOS R6"
    bool isEmpty() const
    {
        return width <= 0 && duration <= 0 && pages <= 0 && artist.isEmpty() && album.isEmpty() && camera.isEmpty();
    }
};

/// True when Panero was built with KFileMetaData (otherwise the columns are not offered).
bool available();
/// True when an extractor plugin for @p mimeType is installed (the package
/// libkf5filemetadata-bin, which Panero's package recommends). Thread-safe.
bool canRead(const QString &mimeType);
/// True for the kinds of files that may have facts (by the name): photos, audio,
/// video, PDF, office documents and e-books. Cheap; for the GUI thread.
bool mayHaveFacts(const QString &path);
/// The facts of the local file @p path, @p size bytes changed at @p modified
/// (seconds); from the cache when the file is unchanged. Thread-safe.
Facts read(const QString &path, qint64 size, qint64 modified);

/// The text of the document @p path (PDF, ODF, OOXML, e-books; whatever an
/// extractor reads) for the search inside documents (FM-2); empty when there
/// is none or Panero was built without KFileMetaData. Thread-safe (one
/// extraction at a time, shared with read()).
QString documentText(const QString &path);
/// "4000 × 3000"; empty without dimensions.
QString dimensionsText(const Facts &facts);
/// "3:25", "1:02:03"; empty for 0.
QString durationText(double seconds);
/// "Canon EOS R6" from the maker and the model, without the maker twice.
QString cameraName(const QString &maker, const QString &model);
}

#endif // PANEROFILEFACTS_H

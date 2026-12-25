/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROQUICKVIEWDATA_H
#define PANEROQUICKVIEWDATA_H

#include <QByteArray>
#include <QDateTime>
#include <QImage>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

#include "../Tools/paneropagerenderer.h"

#include <atomic>
#include <functional>

/**
 * Quick View (D-022): everything that reads a file. These functions run in a
 * worker thread (never in the GUI thread, D-018) and have no widgets, so they
 * can be unit-tested. The widget side (PaneroQuickView) only shows results.
 */
namespace PaneroQuickViewData
{
enum class Kind {
    None,    ///< nothing to show (no item, "..")
    Image,
    Text,
    Folder,
    Archive,
    Pdf,
    Media,
    Other,   ///< file info, hex view on request
};

/// Text: the first 2 MB are shown.
constexpr qint64 TextLimit = 2 * 1024 * 1024;
/// Hex view: the first 64 KB.
constexpr qint64 HexLimit = 64 * 1024;
/// Archive listing: at most this many entries.
constexpr int ArchiveLimit = 20000;
/// Longer lines are shown in pieces: Qt lays out a line as a whole, and one of 400 KB (minified
/// JavaScript) stopped Panero for nine seconds.
constexpr int LineLimit = 10000;
constexpr int ArchiveMs = 10000;

/// Which viewer fits a file of MIME type @p mimeName. @p head (the first few
/// KB, may be empty) decides for unknown types: no NUL bytes = text.
Kind classify(const QString &mimeName, bool isDir, const QByteArray &head = QByteArray());
/// The MIME type of a local file (name and content). Reads the file.
QString mimeTypeOf(const QString &path);
/// True when PDF pages can be shown: Panero PDF is installed, whose engine
/// renders them (PaneroPageRenderer). Quick View sets it.
bool pdfSupported();
void setPdfSupported(bool supported);
/// True for archive MIME types listArchive() understands.
bool isArchiveMime(const QString &mimeName);

// ----- Markdown (TOOLS-SPEC §8) -----
/// Markdown is shown formatted up to this size; larger files as source.
constexpr int MarkdownFormatLimit = 512 * 1024;
/// True for a Markdown file (its MIME type or its extension).
bool isMarkdown(const QString &mimeName, const QString &fileName);
/// The local file an image of a Markdown file refers to: a relative path (against
/// @p baseDir) or a file: URL. Empty for anything else (web, data:): images load only
/// from local paths, so opening a file never reaches the network.
QString markdownImagePath(const QString &baseDir, const QUrl &url);

// ----- text -----
/// The text encoding of @p data: a BOM, valid UTF-8, then KEncodingProber;
/// falls back to ISO-8859-1. Returns an encoding name ("UTF-8", ...).
QByteArray detectEncoding(const QByteArray &data);
/// Decodes @p data with detectEncoding(); @p encoding receives the name.
QString decodeText(const QByteArray &data, QByteArray *encoding = nullptr);

struct TextResult {
    QString text;
    QString shown; ///< the text with very long lines in pieces (LineLimit)
    QVector<int> breaks; ///< the lines of `shown` that go on the one before
    QByteArray encoding;
    qint64 fileSize = 0;
    bool truncated = false;   ///< file larger than the limit
    QString error;
};
TextResult loadText(const QString &path, qint64 limit = TextLimit);
QString breakLongLines(const QString &text, QVector<int> *breaks);

// ----- images -----
struct ImageResult {
    QImage image;             ///< first frame, scaled down to at most maxSide
    QSize originalSize;
    QByteArray format;        ///< "jpeg", "png", ...
    QByteArray animationData; ///< the whole file when animated (played with QMovie)
    int frameCount = 1;
    QString exifDate;         ///< "2024:05:01 12:34:56" when the image has one
    QString error;
};
ImageResult loadImage(const QString &path, int maxSide = 4096);
/// The EXIF date (DateTimeOriginal, else DateTime) of a JPEG file's bytes.
QString exifDate(const QByteArray &jpeg);

// ----- folders -----
struct FolderEntry {
    QString name;
    qint64 size = 0;
    bool isDir = false;
};
struct FolderStats {
    qint64 totalSize = 0;
    qint64 files = 0;
    qint64 folders = 0;
    int errors = 0;            ///< folders that could not be read
    QVector<FolderEntry> largest; ///< the biggest items directly inside, biggest first
    bool finished = false;
    bool cancelled = false;
};
/// Walks @p path (no symlinks followed). @p progress gets intermediate totals
/// about every 250 ms (from the calling thread). Stops early when @p cancel is set.
FolderStats folderStats(const QString &path, const std::atomic<bool> &cancel,
                        const std::function<void(const FolderStats &)> &progress = {}, int largestCount = 12);

// ----- archives -----
struct ArchiveEntry {
    QString path;
    qint64 size = 0;
    QDateTime date;
    bool isDir = false;
};
struct ArchiveResult {
    QVector<ArchiveEntry> entries;
    qint64 totalSize = 0;
    int files = 0;
    int folders = 0;
    bool truncated = false;
    QString tool;   ///< "KArchive", "7z", "unrar"
    QString error;
};
/// Lists an archive's names; nothing is unpacked, neither to a disk nor to memory. Stops after
/// @p maxEntries, after ArchiveMs of reading a compressed one (truncated), and when @p cancel
/// is set (what was found so far is of no use then).
ArchiveResult listArchive(const QString &path, const QString &mimeName, int maxEntries = ArchiveLimit, const std::atomic<bool> *cancel = nullptr);
/// Parses the output of "7z l -slt" (exposed for the unit test).
QVector<ArchiveEntry> parse7zSlt(const QString &output);

// ----- PDF -----
/// One PDF page and the layout, from Panero PDF's engine (PaneroPageRenderer).
using PdfResult = PaneroPageRenderer::Result;

// ----- other files -----
/// "00000000  48 65 6c 6c 6f ...  |Hello...|" lines.
QString hexDump(const QByteArray &data, qint64 offset = 0);
QByteArray readHead(const QString &path, qint64 limit, QString *error = nullptr);
}

#endif // PANEROQUICKVIEWDATA_H

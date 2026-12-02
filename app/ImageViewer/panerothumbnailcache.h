/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTHUMBNAILCACHE_H
#define PANEROTHUMBNAILCACHE_H

#include <QImage>
#include <QString>

/**
 * The shared freedesktop.org thumbnail cache (~/.cache/thumbnails/large,
 * 256 px), which file managers and other programs also use: the photo
 * strip reads thumbnails that already exist and stores the ones it had to
 * make (dev/REVIEW-2026-12.md M6). Entries are tied to the file's
 * modification time, so a changed photo never shows a stale thumbnail.
 * Thread-safe; run on a worker.
 */
namespace PaneroThumbnailCache
{
/// Longest side of a "large" thumbnail.
constexpr int Size = 256;
/// The cached thumbnail of the local file @p path, or a null image when there
/// is none or it is out of date.
QImage load(const QString &path);
/// Stores @p image (scaled to at most Size) as the thumbnail of @p path.
/// Files in network and cloud folders and in the cache itself are skipped.
bool store(const QString &path, const QImage &image);
/// The cache file for @p path (exposed for tests).
QString cacheFile(const QString &path);
}

#endif // PANEROTHUMBNAILCACHE_H

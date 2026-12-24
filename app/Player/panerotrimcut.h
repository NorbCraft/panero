/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTRIMCUT_H
#define PANEROTRIMCUT_H

#include <QString>
#include <QStringList>

#include <functional>

/**
 * Cutting a part out of a video without re-encoding (Panero Player's Trim,
 * TOOLS-SPEC §3.2, D-057 M2), with FFmpeg's libavformat: the packets of the
 * video, sound and subtitle streams between two times are copied into a new
 * file of the same container, with the file's tags (date, place), its
 * chapters, the fonts of a Matroska file and the picture's turn. A copied video can only start at a key frame, so the clip
 * starts at one; it ends at the chosen time.
 *
 * This code runs in the helper program panero-trim (panerotrimhelper.cpp),
 * so a damaged file cannot take Panero down; Panero calls the helper, the
 * unit test calls these functions. Only local files are read and written
 * (the "file" protocol alone). Times are in ms from the start of the file,
 * as the player shows them.
 */
namespace PaneroTrimCut
{
/// The key frames of the video around a time.
struct KeyFrames {
    qint64 before = -1; ///< the last key frame at or before the time; -1: none found
    qint64 after = -1; ///< the first key frame after it; -1: none (the end of the file)
    qint64 duration = 0; ///< the file's length
    QString error; ///< empty, or "open", "no-video", "read"
};
KeyFrames keyFramesAround(const QString &path, qint64 ms);

/// Where a clip of [@p wanted, @p end) starts: the nearer of the two key
/// frames; the one before when the one after leaves less than 100 ms.
qint64 snappedStart(const KeyFrames &frames, qint64 wanted, qint64 end);

/// A clip written, or why not.
struct Clip {
    QString error; ///< empty: done; "open", "no-video", "format", "write", "read", "stopped"
    QString detail; ///< FFmpeg's own words, for the log
    qint64 start = -1; ///< where the clip starts in the source (its key frame)
    qint64 duration = 0;
    int streams = 0;
    QStringList left; ///< what the clip does not have: "cover", "data" (sensor tracks), "attachments"
};

/// Copies [@p start, @p end) of @p source into @p target, whose suffix
/// names the container (the source's). The video starts at the key frame at
/// or before @p start. @p progress gets 0–100 and returns false to stop;
/// on any error the target is left for the caller to remove.
Clip cut(const QString &source, qint64 start, qint64 end, const QString &target, const std::function<bool(int)> &progress);

/// Reads @p path back: its length and streams (the check after a cut).
Clip inspect(const QString &path);
}

#endif // PANEROTRIMCUT_H

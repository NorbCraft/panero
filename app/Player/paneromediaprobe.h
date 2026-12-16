/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMEDIAPROBE_H
#define PANEROMEDIAPROBE_H

#include "../Tools/paneromediaview.h"

/**
 * Reads a media file without playing it (Panero Player, Phase 27): its
 * length, whether it has a picture, its tags, and a frame of a video or an
 * audio file's embedded cover, with FFmpeg's libraries (libavformat,
 * libavcodec, libswscale; they come with libmpv). Only local files are read
 * (the "file" protocol alone, so a playlist file cannot reach the network).
 * Thread-safe; the strips and Quick View call it on workers.
 */
namespace PaneroMediaProbe
{
PaneroMediaProvider::Probe probe(const QString &path, int frameSide);
}

#endif // PANEROMEDIAPROBE_H

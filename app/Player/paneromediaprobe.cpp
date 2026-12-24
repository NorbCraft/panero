/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromediaprobe.h"

#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QTransform>

#include <cmath>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/dict.h>
#include <libavutil/display.h>
#include <libswscale/swscale.h>
}

namespace
{
void quietLogs()
{
    // FFmpeg writes warnings about damaged files to stderr; the probe reports them itself
    static const bool once = []() {
        av_log_set_level(AV_LOG_QUIET);
        return true;
    }();
    Q_UNUSED(once);
}

QString tag(AVDictionary *first, AVDictionary *second, const char *key)
{
    for (AVDictionary *dictionary : {first, second}) {
        const AVDictionaryEntry *entry = dictionary ? av_dict_get(dictionary, key, nullptr, 0) : nullptr;
        if (entry && entry->value && *entry->value)
            return QString::fromUtf8(entry->value).simplified();
    }
    return QString();
}

/// The turn the file asks for, clockwise in quarter turns (0, 90, 180, 270), as libmpv
/// applies it: a phone held upright records its video turned.
int pictureTurn(const AVStream *stream)
{
    const int32_t *matrix = nullptr;
#if LIBAVFORMAT_VERSION_INT >= AV_VERSION_INT(60, 15, 100)
    if (const AVPacketSideData *data = av_packet_side_data_get(stream->codecpar->coded_side_data, stream->codecpar->nb_coded_side_data,
                                                              AV_PKT_DATA_DISPLAYMATRIX)) {
        if (data->size >= 9 * sizeof(int32_t))
            matrix = reinterpret_cast<const int32_t *>(data->data);
    }
#else
    size_t size = 0;
    const uint8_t *data = av_stream_get_side_data(stream, AV_PKT_DATA_DISPLAYMATRIX, &size);
    if (data && size >= 9 * sizeof(int32_t))
        matrix = reinterpret_cast<const int32_t *>(data);
#endif
    if (!matrix)
        return 0;
    const double counterClockwise = av_display_rotation_get(matrix);
    if (std::isnan(counterClockwise))
        return 0;
    const int clockwise = int(std::lround(-counterClockwise));
    return ((clockwise % 360 + 360) % 360 + 45) / 90 % 4 * 90;
}

/// @p frame as an image whose longer side is at most @p side.
QImage toImage(const AVFrame *frame, int side, AVRational aspect)
{
    if (!frame || frame->width <= 0 || frame->height <= 0)
        return QImage();
    // non-square pixels: the picture's shown width
    double width = frame->width;
    if (aspect.num > 0 && aspect.den > 0)
        width = width * aspect.num / aspect.den;
    QSize size(qMax(1, int(width)), frame->height);
    size.scale(QSize(side, side), Qt::KeepAspectRatio);
    size = size.boundedTo(QSize(qMax(1, int(width)), frame->height)).expandedTo(QSize(1, 1));
    SwsContext *scale = sws_getContext(frame->width, frame->height, AVPixelFormat(frame->format), size.width(), size.height(),
                                       AV_PIX_FMT_RGB32, SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!scale)
        return QImage();
    QImage image(size, QImage::Format_RGB32);
    uint8_t *planes[4] = {image.bits(), nullptr, nullptr, nullptr};
    int strides[4] = {int(image.bytesPerLine()), 0, 0, 0};
    sws_scale(scale, frame->data, frame->linesize, 0, frame->height, planes, strides);
    sws_freeContext(scale);
    return image;
}

/// Decodes the first frame of @p stream at or after @p target (stream time
/// base), or the attached picture when the stream is a cover. @p keyFrame:
/// the key frame before @p target is enough (no decoding up to it).
QImage decodeFrame(AVFormatContext *format, AVStream *stream, int64_t target, int side, bool keyFrame = false)
{
    const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec)
        return QImage();
    AVCodecContext *context = avcodec_alloc_context3(codec);
    if (!context)
        return QImage();
    QImage image;
    AVFrame *frame = av_frame_alloc();
    AVPacket *packet = av_packet_alloc();
    context->thread_count = 1; // the callers run many probes side by side
    const bool cover = stream->disposition & AV_DISPOSITION_ATTACHED_PIC;
    if (frame && packet && avcodec_parameters_to_context(context, stream->codecpar) >= 0 && avcodec_open2(context, codec, nullptr) >= 0) {
        if (cover) {
            if (avcodec_send_packet(context, &stream->attached_pic) >= 0 && avcodec_receive_frame(context, frame) >= 0)
                image = toImage(frame, side, stream->sample_aspect_ratio);
        } else {
            if (target > 0)
                av_seek_frame(format, stream->index, target, AVSEEK_FLAG_BACKWARD);
            // a few hundred packets at most: a damaged file must not keep a worker
            bool fallback = false;
            for (int packets = 0; packets < 400 && image.isNull(); ++packets) {
                const int read = av_read_frame(format, packet);
                if (read < 0) {
                    avcodec_send_packet(context, nullptr); // drain
                } else if (packet->stream_index != stream->index) {
                    av_packet_unref(packet);
                    continue;
                } else {
                    avcodec_send_packet(context, packet);
                    av_packet_unref(packet);
                }
                while (avcodec_receive_frame(context, frame) >= 0) {
                    const int64_t pts = frame->best_effort_timestamp;
                    // the frame at the target, or the last one before the file ends
                    if (keyFrame || pts == AV_NOPTS_VALUE || pts >= target || read < 0 || fallback) {
                        image = toImage(frame, side, frame->sample_aspect_ratio.num ? frame->sample_aspect_ratio : stream->sample_aspect_ratio);
                        break;
                    }
                }
                if (read < 0)
                    break;
                if (packets > 200)
                    fallback = true; // far from the target: any next frame will do
            }
        }
    }
    av_packet_free(&packet);
    av_frame_free(&frame);
    avcodec_free_context(&context);
    return image;
}

/// Opens a local file (the "file" protocol only) and reads its streams; null on failure.
AVFormatContext *openLocal(const QString &path, QString *error)
{
    quietLogs();
    const QFileInfo info(path);
    if (!info.isFile() || !info.isReadable()) {
        *error = QStringLiteral("open");
        return nullptr;
    }
    AVDictionary *options = nullptr;
    av_dict_set(&options, "protocol_whitelist", "file", 0);
    AVFormatContext *format = nullptr;
    // "file:" so a name with a colon is never taken for a protocol
    const QByteArray url = "file:" + info.absoluteFilePath().toUtf8();
    const int opened = avformat_open_input(&format, url.constData(), nullptr, &options);
    av_dict_free(&options);
    if (opened < 0 || !format) {
        *error = QStringLiteral("open");
        return nullptr;
    }
    if (avformat_find_stream_info(format, nullptr) < 0) {
        avformat_close_input(&format);
        *error = QStringLiteral("streams");
        return nullptr;
    }
    return format;
}

QImage readScaled(const QString &path, int side)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QSize size = reader.size();
    if (size.isValid() && (size.width() > side || size.height() > side)) {
        size.scale(QSize(side, side), Qt::KeepAspectRatio);
        reader.setScaledSize(size);
    }
    return reader.read();
}
}

QString PaneroMediaProbe::folderCover(const QString &folder)
{
    const QDir dir(folder);
    const QStringList images = dir.entryList({QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png"), QStringLiteral("*.webp")},
                                             QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase);
    for (const char *wanted : {"cover", "folder", "front", "album"}) {
        for (const QString &image : images) {
            if (QFileInfo(image).completeBaseName().compare(QLatin1String(wanted), Qt::CaseInsensitive) == 0)
                return dir.absoluteFilePath(image);
        }
    }
    return QString();
}

QImage PaneroMediaProbe::frameAt(const QString &path, qint64 ms, int side)
{
    QString error;
    AVFormatContext *format = openLocal(path, &error);
    if (!format)
        return QImage();
    QImage image;
    for (unsigned i = 0; i < format->nb_streams; ++i) {
        AVStream *stream = format->streams[i];
        if (stream->codecpar->codec_type != AVMEDIA_TYPE_VIDEO || (stream->disposition & AV_DISPOSITION_ATTACHED_PIC))
            continue;
        const int64_t target = av_rescale_q(qMax<qint64>(0, ms), AVRational{1, 1000}, stream->time_base)
            + (stream->start_time != AV_NOPTS_VALUE ? stream->start_time : 0);
        image = decodeFrame(format, stream, target, side, true);
        // an upright phone video is stored lying on its side
        if (const int turn = image.isNull() ? 0 : pictureTurn(stream))
            image = image.transformed(QTransform().rotate(turn));
        break;
    }
    avformat_close_input(&format);
    return image;
}

PaneroMediaProvider::Probe PaneroMediaProbe::probe(const QString &path, int frameSide)
{
    PaneroMediaProvider::Probe result;
    AVFormatContext *format = openLocal(path, &result.error);
    if (!format)
        return result;
    if (format->duration != AV_NOPTS_VALUE && format->duration > 0)
        result.duration = format->duration / 1000;
    AVStream *picture = nullptr;
    AVStream *cover = nullptr;
    AVDictionary *audioTags = nullptr;
    for (unsigned i = 0; i < format->nb_streams; ++i) {
        AVStream *stream = format->streams[i];
        if (stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            if (stream->disposition & AV_DISPOSITION_ATTACHED_PIC) {
                if (!cover)
                    cover = stream;
            } else if (!picture) {
                picture = stream;
            }
        } else if (stream->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && !audioTags) {
            audioTags = stream->metadata; // Ogg keeps its tags on the stream
        }
    }
    result.title = tag(format->metadata, audioTags, "title");
    result.artist = tag(format->metadata, audioTags, "artist");
    result.album = tag(format->metadata, audioTags, "album");
    const int turn = picture ? pictureTurn(picture) : 0;
    if (picture) {
        result.video = true;
        result.size = QSize(picture->codecpar->width, picture->codecpar->height);
        if (turn == 90 || turn == 270)
            result.size.transpose();
    }
    if (frameSide > 0) {
        if (picture) {
            // a tenth into the video, at most 5 s: the first frames are often black
            const int64_t at = result.duration > 0 ? qMin<int64_t>(result.duration / 10, 5000) : 0;
            const int64_t target = av_rescale_q(at, AVRational{1, 1000}, picture->time_base)
                + (picture->start_time != AV_NOPTS_VALUE ? picture->start_time : 0);
            result.frame = decodeFrame(format, picture, at > 0 ? target : 0, frameSide);
            if (turn && !result.frame.isNull())
                result.frame = result.frame.transformed(QTransform().rotate(turn));
        } else if (cover) {
            result.frame = decodeFrame(format, cover, 0, frameSide);
        }
    }
    avformat_close_input(&format);
    if (frameSide > 0 && !picture && result.frame.isNull()) {
        const QString image = folderCover(QFileInfo(path).absolutePath());
        if (!image.isEmpty())
            result.frame = readScaled(image, frameSide);
    }
    if (!picture && result.duration < 0 && !cover && !audioTags)
        result.error = QStringLiteral("streams");
    return result;
}

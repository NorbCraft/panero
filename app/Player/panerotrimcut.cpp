/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotrimcut.h"

#include <QFileInfo>
#include <QVector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/mathematics.h>
#include <libavutil/mem.h>
}

namespace
{
/// A damaged file must not keep the helper busy for ever: the packets read
/// to find a key frame (a long group of pictures is a few thousand).
const int MostPacketsForKeyFrames = 60000;

void quietLogs()
{
    static const bool once = []() {
        av_log_set_level(AV_LOG_QUIET);
        return true;
    }();
    Q_UNUSED(once);
}

QString message(int code)
{
    char text[AV_ERROR_MAX_STRING_SIZE] = {0};
    av_strerror(code, text, sizeof text);
    return QString::fromUtf8(text);
}

QByteArray fileUrl(const QString &path)
{
    // "file:" so a name with a colon is never taken for a protocol
    return "file:" + QFileInfo(path).absoluteFilePath().toUtf8();
}

/// An opened input that closes itself.
class Input
{
public:
    ~Input()
    {
        if (format)
            avformat_close_input(&format);
    }
    /// 0, or FFmpeg's error.
    int open(const QString &path)
    {
        quietLogs();
        AVDictionary *options = nullptr;
        av_dict_set(&options, "protocol_whitelist", "file", 0);
        int result = avformat_open_input(&format, fileUrl(path).constData(), nullptr, &options);
        av_dict_free(&options);
        if (result >= 0)
            result = avformat_find_stream_info(format, nullptr);
        return result;
    }
    /// The video stream (not a cover picture), or -1.
    int video() const
    {
        int found = -1;
        for (unsigned i = 0; i < format->nb_streams; ++i) {
            const AVStream *stream = format->streams[i];
            if (stream->codecpar->codec_type != AVMEDIA_TYPE_VIDEO || (stream->disposition & AV_DISPOSITION_ATTACHED_PIC))
                continue;
            if (found < 0 || (stream->disposition & AV_DISPOSITION_DEFAULT))
                found = int(i);
            if (stream->disposition & AV_DISPOSITION_DEFAULT)
                break;
        }
        return found;
    }
    /// The file's first time (µs): the player counts from it.
    int64_t origin() const
    {
        return format->start_time == AV_NOPTS_VALUE ? 0 : format->start_time;
    }
    int64_t toStream(qint64 ms, int index) const
    {
        return av_rescale_q(ms * 1000 + origin(), AV_TIME_BASE_Q, format->streams[index]->time_base);
    }
    qint64 toMs(int64_t timestamp, int index) const
    {
        const int64_t us = av_rescale_q_rnd(timestamp, format->streams[index]->time_base, AV_TIME_BASE_Q,
                                            AVRounding(AV_ROUND_NEAR_INF | AV_ROUND_PASS_MINMAX));
        return (us - origin() + 500) / 1000;
    }
    qint64 durationMs() const
    {
        return format->duration == AV_NOPTS_VALUE || format->duration < 0 ? 0 : format->duration / 1000;
    }

    AVFormatContext *format = nullptr;
};

int64_t timeOf(const AVPacket *packet)
{
    return packet->pts != AV_NOPTS_VALUE ? packet->pts : packet->dts;
}

/// The key frames of stream @p index around @p target (its own units): the
/// last at or before, the first after; AV_NOPTS_VALUE when not found.
/// Reads from a seek to @p target, and from the start when that lands late.
bool scanKeys(Input &input, int index, int64_t target, int64_t *before, int64_t *after)
{
    *before = AV_NOPTS_VALUE;
    *after = AV_NOPTS_VALUE;
    AVPacket *packet = av_packet_alloc();
    if (!packet)
        return false;
    bool readSome = false;
    for (int pass = 0; pass < 2 && *before == AV_NOPTS_VALUE; ++pass) {
        if (pass == 0)
            av_seek_frame(input.format, index, target, AVSEEK_FLAG_BACKWARD);
        else
            avformat_seek_file(input.format, -1, INT64_MIN, input.origin(), input.origin(), 0); // from the start
        *after = AV_NOPTS_VALUE;
        for (int packets = 0; packets < MostPacketsForKeyFrames; ++packets) {
            if (av_read_frame(input.format, packet) < 0)
                break;
            readSome = true;
            const bool key = packet->stream_index == index && (packet->flags & AV_PKT_FLAG_KEY);
            const int64_t time = timeOf(packet);
            av_packet_unref(packet);
            if (!key || time == AV_NOPTS_VALUE)
                continue;
            if (time <= target) {
                *before = time;
            } else {
                *after = time;
                break;
            }
        }
    }
    av_packet_free(&packet);
    return readSome;
}

/// The codec tag to keep (as FFmpeg's own stream copy decides): the
/// source's, unless the container knows the codec by another tag.
unsigned int keptTag(const AVOutputFormat *format, const AVCodecParameters *parameters)
{
    unsigned int other = 0;
    if (!format->codec_tag || av_codec_get_id(format->codec_tag, parameters->codec_tag) == parameters->codec_id
        || !av_codec_get_tag2(format->codec_tag, parameters->codec_id, &other))
        return parameters->codec_tag;
    return 0;
}

/// An output that closes and frees itself.
class Output
{
public:
    ~Output()
    {
        if (format) {
            if (format->pb)
                avio_closep(&format->pb);
            avformat_free_context(format);
        }
    }
    AVFormatContext *format = nullptr;
};
}

namespace PaneroTrimCut
{
KeyFrames keyFramesAround(const QString &path, qint64 ms)
{
    KeyFrames frames;
    Input input;
    if (input.open(path) < 0) {
        frames.error = QStringLiteral("open");
        return frames;
    }
    frames.duration = input.durationMs();
    const int video = input.video();
    if (video < 0) {
        frames.error = QStringLiteral("no-video");
        return frames;
    }
    // half a millisecond more: a key frame shown as 12.400 s is at 12.400 s
    const int64_t target = av_rescale_q(qMax<qint64>(0, ms) * 1000 + 500 + input.origin(), AV_TIME_BASE_Q, input.format->streams[video]->time_base);
    int64_t before = AV_NOPTS_VALUE;
    int64_t after = AV_NOPTS_VALUE;
    if (!scanKeys(input, video, target, &before, &after)) {
        frames.error = QStringLiteral("read");
        return frames;
    }
    if (before != AV_NOPTS_VALUE)
        frames.before = qMax<qint64>(0, input.toMs(before, video));
    if (after != AV_NOPTS_VALUE)
        frames.after = qMax<qint64>(0, input.toMs(after, video));
    if (frames.before < 0 && frames.after < 0)
        frames.error = QStringLiteral("read");
    return frames;
}

qint64 snappedStart(const KeyFrames &frames, qint64 wanted, qint64 end)
{
    const bool afterFits = frames.after >= 0 && frames.after < end - 100;
    if (frames.before < 0)
        return afterFits ? frames.after : -1;
    if (afterFits && frames.after - wanted < wanted - frames.before)
        return frames.after;
    return frames.before;
}

Clip cut(const QString &source, qint64 start, qint64 end, const QString &target, const std::function<bool(int)> &progress)
{
    Clip clip;
    Input input;
    int result = input.open(source);
    if (result < 0) {
        clip.error = QStringLiteral("open");
        clip.detail = message(result);
        return clip;
    }
    const int video = input.video();
    if (video < 0) {
        clip.error = QStringLiteral("no-video");
        return clip;
    }
    AVStream *videoStream = input.format->streams[video];

    // the key frame the clip starts at (the caller snapped the start to it)
    int64_t key = AV_NOPTS_VALUE;
    int64_t next = AV_NOPTS_VALUE;
    const int64_t wanted = av_rescale_q(qMax<qint64>(0, start) * 1000 + 500 + input.origin(), AV_TIME_BASE_Q, videoStream->time_base);
    if (!scanKeys(input, video, wanted, &key, &next) || key == AV_NOPTS_VALUE) {
        clip.error = QStringLiteral("read");
        return clip;
    }
    const int64_t keyUs = av_rescale_q(key, videoStream->time_base, AV_TIME_BASE_Q);
    const int64_t endUs = qMax<qint64>(0, end) * 1000 + input.origin();
    if (endUs <= keyUs) {
        clip.error = QStringLiteral("read");
        return clip;
    }
    clip.start = qMax<qint64>(0, input.toMs(key, video));

    // the new file: the source's container, its video, sound and subtitles
    Output output;
    result = avformat_alloc_output_context2(&output.format, nullptr, nullptr, QFileInfo(target).fileName().toUtf8().constData());
    if (result < 0 || !output.format) {
        clip.error = QStringLiteral("format");
        clip.detail = message(result);
        return clip;
    }
    const bool matroska = qstrcmp(output.format->oformat->name, "matroska") == 0;
    const auto leave = [&clip](const QString &what) {
        if (!clip.left.contains(what))
            clip.left << what;
    };
    QVector<int> map(int(input.format->nb_streams), -1);
    for (unsigned i = 0; i < input.format->nb_streams; ++i) {
        const AVStream *stream = input.format->streams[i];
        const AVMediaType type = stream->codecpar->codec_type;
        const bool attachment = type == AVMEDIA_TYPE_ATTACHMENT;
        if (attachment && !matroska) {
            leave(QStringLiteral("attachments"));
            continue;
        }
        if (type != AVMEDIA_TYPE_VIDEO && type != AVMEDIA_TYPE_AUDIO && type != AVMEDIA_TYPE_SUBTITLE && !attachment) {
            // time codes are written from the tags; a phone's sensor tracks stay out
            if (type == AVMEDIA_TYPE_DATA && stream->codecpar->codec_tag != MKTAG('t', 'm', 'c', 'd'))
                leave(QStringLiteral("data"));
            continue;
        }
        if (type == AVMEDIA_TYPE_VIDEO && (stream->disposition & AV_DISPOSITION_ATTACHED_PIC)) {
            leave(QStringLiteral("cover"));
            continue;
        }
        // 0: the container cannot hold it; below 0: it cannot tell (the source's container held it)
        if (!attachment && avformat_query_codec(output.format->oformat, stream->codecpar->codec_id, FF_COMPLIANCE_NORMAL) == 0)
            continue;
        AVStream *copy = avformat_new_stream(output.format, nullptr);
        if (!copy || avcodec_parameters_copy(copy->codecpar, stream->codecpar) < 0) {
            clip.error = QStringLiteral("format");
            return clip;
        }
        copy->codecpar->codec_tag = keptTag(output.format->oformat, stream->codecpar);
        copy->time_base = stream->time_base;
        copy->sample_aspect_ratio = stream->sample_aspect_ratio;
        copy->avg_frame_rate = stream->avg_frame_rate;
        copy->r_frame_rate = stream->r_frame_rate;
        copy->disposition = stream->disposition;
        av_dict_copy(&copy->metadata, stream->metadata, 0);
#if LIBAVFORMAT_VERSION_INT < AV_VERSION_INT(60, 15, 100)
        // before FFmpeg 6.1 the picture's turn is the stream's side data
        for (int s = 0; s < stream->nb_side_data; ++s) {
            const AVPacketSideData &data = stream->side_data[s];
            if (uint8_t *kept = av_stream_new_side_data(copy, data.type, data.size))
                memcpy(kept, data.data, data.size);
        }
#endif
        if (!attachment) // (its bytes are in the stream itself, no packets follow)
            map[int(i)] = copy->index;
    }
    if (map.at(video) < 0) {
        clip.error = QStringLiteral("format");
        return clip;
    }
    clip.streams = int(output.format->nb_streams);
    av_dict_copy(&output.format->metadata, input.format->metadata, 0); // the date taken, the place
    // the chapters of the part that is kept, moved with it
    for (unsigned i = 0; i < input.format->nb_chapters; ++i) {
        const AVChapter *chapter = input.format->chapters[i];
        const int64_t from = qMax(av_rescale_q(chapter->start, chapter->time_base, AV_TIME_BASE_Q), keyUs);
        const int64_t to = qMin(av_rescale_q(chapter->end, chapter->time_base, AV_TIME_BASE_Q), endUs);
        if (to <= from)
            continue;
        auto *copy = static_cast<AVChapter *>(av_mallocz(sizeof(AVChapter)));
        if (!copy)
            break;
        copy->id = chapter->id;
        copy->time_base = AV_TIME_BASE_Q;
        copy->start = from - keyUs;
        copy->end = to - keyUs;
        av_dict_copy(&copy->metadata, chapter->metadata, 0);
        if (av_dynarray_add_nofree(&output.format->chapters, reinterpret_cast<int *>(&output.format->nb_chapters), copy) < 0) {
            av_dict_free(&copy->metadata);
            av_free(copy);
            break;
        }
    }
    // the first packets of a video with B-frames are decoded before they are shown
    output.format->avoid_negative_ts = AVFMT_AVOID_NEG_TS_MAKE_ZERO;

    AVDictionary *options = nullptr;
    av_dict_set(&options, "protocol_whitelist", "file", 0);
    result = avio_open2(&output.format->pb, fileUrl(target).constData(), AVIO_FLAG_WRITE, nullptr, &options);
    av_dict_free(&options);
    if (result < 0) {
        clip.error = QStringLiteral("write");
        clip.detail = message(result);
        return clip;
    }
    // an iPhone's place, camera and local time are in tags of Apple's own, which
    // the MOV writer leaves out unless it is asked for them (review 7-15)
    AVDictionary *headerOptions = nullptr;
    if (av_dict_get(input.format->metadata, "com.apple.quicktime.", nullptr, AV_DICT_IGNORE_SUFFIX))
        av_dict_set(&headerOptions, "movflags", "use_metadata_tags", 0);
    result = avformat_write_header(output.format, &headerOptions);
    av_dict_free(&headerOptions);
    if (result < 0) {
        clip.error = QStringLiteral("format");
        clip.detail = message(result);
        return clip;
    }

    // from the key frame to the end: the packets copied as they are, their times moved
    av_seek_frame(input.format, video, key, AVSEEK_FLAG_BACKWARD);
    AVPacket *packet = av_packet_alloc();
    QVector<bool> done(map.size(), false);
    bool videoStarted = false;
    int64_t lastUs = keyUs;
    int percent = -1;
    while (true) {
        result = av_read_frame(input.format, packet);
        if (result < 0)
            break;
        const int index = packet->stream_index;
        if (index < 0 || index >= map.size() || map.at(index) < 0 || done.at(index) || timeOf(packet) == AV_NOPTS_VALUE) {
            av_packet_unref(packet);
            continue;
        }
        AVStream *stream = input.format->streams[index];
        const int64_t timeUs = av_rescale_q(timeOf(packet), stream->time_base, AV_TIME_BASE_Q);
        const int64_t decodeUs = packet->dts != AV_NOPTS_VALUE ? av_rescale_q(packet->dts, stream->time_base, AV_TIME_BASE_Q) : timeUs;
        if (index == video && !videoStarted) {
            if (!(packet->flags & AV_PKT_FLAG_KEY) || timeOf(packet) < key) {
                av_packet_unref(packet);
                continue;
            }
            videoStarted = true;
        }
        if (decodeUs >= endUs) {
            // decoding order: nothing later in this stream is shown before the end
            done[index] = true;
            av_packet_unref(packet);
            bool all = true;
            for (int i = 0; i < map.size(); ++i)
                all = all && (map.at(i) < 0 || done.at(i));
            if (all || (done.at(video) && decodeUs > endUs + 2 * AV_TIME_BASE))
                break;
            continue;
        }
        // before the key frame (the sound read ahead, frames that need the part cut off) or after the end
        if (timeUs < keyUs || timeUs >= endUs) {
            av_packet_unref(packet);
            continue;
        }
        lastUs = qMax(lastUs, timeUs);
        const int64_t shift = av_rescale_q(keyUs, AV_TIME_BASE_Q, stream->time_base);
        if (packet->pts != AV_NOPTS_VALUE)
            packet->pts -= shift;
        if (packet->dts != AV_NOPTS_VALUE)
            packet->dts -= shift;
        AVStream *copy = output.format->streams[map.at(index)];
        av_packet_rescale_ts(packet, stream->time_base, copy->time_base);
        packet->stream_index = copy->index;
        packet->pos = -1;
        result = av_interleaved_write_frame(output.format, packet); // takes the packet
        if (result < 0) {
            av_packet_free(&packet);
            clip.error = QStringLiteral("write");
            clip.detail = message(result);
            return clip;
        }
        if (index == video && progress) {
            const int now = int(qBound<int64_t>(0, (decodeUs - keyUs) * 100 / qMax<int64_t>(1, endUs - keyUs), 99));
            if (now != percent) {
                percent = now;
                if (!progress(percent)) {
                    av_packet_free(&packet);
                    clip.error = QStringLiteral("stopped");
                    return clip;
                }
            }
        }
    }
    av_packet_free(&packet);
    // only the end of the film ends it early: a drive that is gone or a damaged part does not
    // make a clip that is shorter than the one wanted (review 3-22). The MP4 reader answers
    // "the end" also when the drive fails (the file itself knows) and when the file is not
    // there to its end (its index knows).
    int broken = result < 0 && result != AVERROR_EOF ? result : input.format->pb ? input.format->pb->error : 0;
    if (broken == AVERROR_EOF)
        broken = 0;
    bool shorter = false;
    if (result == AVERROR_EOF && input.format->duration > 0 && input.format->duration_estimation_method != AVFMT_DURATION_FROM_BITRATE) {
        const int64_t wanted = qMin<int64_t>(endUs, input.origin() + input.format->duration);
        shorter = wanted - lastUs > qMax<int64_t>(2 * AV_TIME_BASE, (wanted - keyUs) / 20);
    }
    if (!videoStarted || broken < 0 || shorter) {
        clip.error = QStringLiteral("read");
        clip.detail = broken < 0 ? message(broken) : QString();
        return clip;
    }
    result = av_write_trailer(output.format);
    if (result < 0) {
        clip.error = QStringLiteral("write");
        clip.detail = message(result);
        return clip;
    }
    result = avio_closep(&output.format->pb);
    if (result < 0) {
        clip.error = QStringLiteral("write");
        clip.detail = message(result);
        return clip;
    }
    clip.duration = (lastUs - keyUs) / 1000;
    if (progress)
        progress(100);
    return clip;
}

Clip inspect(const QString &path)
{
    Clip clip;
    Input input;
    const int result = input.open(path);
    if (result < 0) {
        clip.error = QStringLiteral("open");
        clip.detail = message(result);
        return clip;
    }
    if (input.video() < 0)
        clip.error = QStringLiteral("no-video");
    clip.start = 0;
    clip.duration = input.durationMs();
    clip.streams = int(input.format->nb_streams);
    return clip;
}
}

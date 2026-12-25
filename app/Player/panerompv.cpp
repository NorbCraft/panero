/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerompv.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QTransform>
#include <QVector>
#include <QWaitCondition>

#include <mpv/client.h>

#include <clocale>
#include <cstring>
#include <thread>

namespace
{
enum Property : uint64_t {
    TimePos = 1,
    Duration,
    Pause,
    Mute,
    Volume,
    Speed,
    EofReached,
    TrackList,
    ChapterList,
    MediaTitle,
    DisplayWidth,
    DisplayHeight,
    PictureTurn,
};

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

QString nodeString(const mpv_node &node)
{
    return node.format == MPV_FORMAT_STRING && node.u.string ? QString::fromUtf8(node.u.string) : QString();
}

qint64 nodeInt(const mpv_node &node)
{
    if (node.format == MPV_FORMAT_INT64)
        return node.u.int64;
    if (node.format == MPV_FORMAT_DOUBLE)
        return qint64(node.u.double_);
    return 0;
}

bool nodeFlag(const mpv_node &node)
{
    return node.format == MPV_FORMAT_FLAG && node.u.flag;
}

/// Calls @p each(key, value) for the entries of a map node.
template<typename Each>
void forEachEntry(const mpv_node &node, Each each)
{
    if (node.format != MPV_FORMAT_NODE_MAP || !node.u.list)
        return;
    for (int i = 0; i < node.u.list->num; ++i)
        each(node.u.list->keys[i], node.u.list->values[i]);
}

/// A string node that points into @p storage (kept alive by the caller).
mpv_node stringNode(const QByteArray &storage)
{
    mpv_node node;
    node.format = MPV_FORMAT_STRING;
    node.u.string = const_cast<char *>(storage.constData());
    return node;
}

// Ending libmpv waits for its threads, and one of them may be reading from a cloud drive or
// a server that does not answer: all of Panero stood still when such a video was closed. So
// a core ends on a thread of its own, and only quitting waits for it, for a moment.
struct Endings {
    QMutex mutex;
    QWaitCondition done;
    int running = 0;
};

Endings &endings()
{
    static auto *instance = new Endings; // never deleted: a thread may still use it at the end
    return *instance;
}

void endCore(mpv_handle *handle)
{
    {
        QMutexLocker lock(&endings().mutex);
        ++endings().running;
    }
    std::thread([handle]() {
        mpv_terminate_destroy(handle);
        QMutexLocker lock(&endings().mutex);
        --endings().running;
        endings().done.wakeAll();
    }).detach();
}

void waitForEndings()
{
    QElapsedTimer timer;
    timer.start();
    constexpr int most = 3000;
    QMutexLocker lock(&endings().mutex);
    while (endings().running > 0 && timer.elapsed() < most)
        endings().done.wait(&endings().mutex, static_cast<unsigned long>(qMax<qint64>(1, most - timer.elapsed())));
}
}

PaneroMpv::PaneroMpv(QObject *parent)
    : QObject(parent)
{
    // libmpv reads numbers with the C library: it refuses to start under a locale with decimal commas
    std::setlocale(LC_NUMERIC, "C");
    m_handle = mpv_create();
    if (!m_handle)
        return;
    const char *const options[][2] = {
        {"config", "no"}, // no ~/.config/mpv: Panero behaves the same for everyone
        {"terminal", "no"},
        {"vo", "libmpv"}, // the picture goes to Panero's surface, never a window of mpv's own
        // hardware decoding where it is known to work; the main graphics chip's (VA-API) first:
        // on a laptop with a second graphics card, that card stays asleep
        {"hwdec", "vaapi-copy,auto-copy-safe"},
        // libmpv 0.37's better chroma scalers turn the colour of a hardware-decoded video that
        // is turned (a phone held upright) differently from its picture: colours ghosted across
        // the frame in Panero Player (owner's test of 0.8.0~dev.1, found on 2026-12-19)
        {"cscale", "bilinear"},
        {"keep-open", "yes"}, // the end stays on screen, paused; Panero decides what follows
        {"idle", "yes"},
        {"input-default-bindings", "no"},
        {"input-vo-keyboard", "no"},
        {"input-cursor", "no"},
        {"osc", "no"},
        {"osd-level", "0"},
        {"ytdl", "no"},
        {"load-scripts", "no"},
        {"load-stats-overlay", "no"},
        {"load-osd-console", "no"},
        {"load-auto-profiles", "no"},
        {"access-references", "no"}, // a file never pulls in other files or addresses
        {"load-unsafe-playlists", "no"},
        {"audio-display", "no"}, // covers are Panero's to show (TOOLS-SPEC §3.1)
        {"sub-auto", "exact"}, // film.srt, film.en.srt … next to film.mkv
        {"prefetch-playlist", "yes"},
        {"gapless-audio", "weak"},
        {"audio-client-name", "Panero"},
        {"audio-fallback-to-null", "yes"}, // no sound device: the video still plays
        {"title", "Panero Player"},
    };
    for (const auto &option : options)
        mpv_set_option_string(m_handle, option[0], option[1]);
    // the window tests: never a real sound device
    const QByteArray audioOutput = qgetenv("PANERO_PLAYER_AUDIO_OUTPUT");
    if (!audioOutput.isEmpty())
        mpv_set_option_string(m_handle, "ao", audioOutput.constData());
    if (mpv_initialize(m_handle) < 0) {
        qWarning("Panero Player: libmpv could not start");
        mpv_terminate_destroy(m_handle);
        m_handle = nullptr;
        return;
    }
    mpv_observe_property(m_handle, TimePos, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_handle, Duration, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_handle, Pause, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(m_handle, Mute, "mute", MPV_FORMAT_FLAG);
    mpv_observe_property(m_handle, Volume, "volume", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_handle, Speed, "speed", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_handle, EofReached, "eof-reached", MPV_FORMAT_FLAG);
    mpv_observe_property(m_handle, TrackList, "track-list", MPV_FORMAT_NODE);
    mpv_observe_property(m_handle, ChapterList, "chapter-list", MPV_FORMAT_NODE);
    mpv_observe_property(m_handle, MediaTitle, "media-title", MPV_FORMAT_STRING);
    mpv_observe_property(m_handle, DisplayWidth, "dwidth", MPV_FORMAT_INT64);
    mpv_observe_property(m_handle, DisplayHeight, "dheight", MPV_FORMAT_INT64);
    // the file's turn as decoded: also when libmpv does not turn the picture itself
    mpv_observe_property(m_handle, PictureTurn, "video-dec-params/rotate", MPV_FORMAT_INT64);

    m_positionTimer.setSingleShot(true);
    connect(&m_positionTimer, &QTimer::timeout, this, [this]() {
        emitChanged(false);
    });
    mpv_set_wakeup_callback(m_handle, &PaneroMpv::wakeup, this);
    if (tracing()) {
        // libmpv's warnings in the trace; PANERO_PLAYER_LOG=v (or debug) for more
        const QByteArray level = qEnvironmentVariableIsEmpty("PANERO_PLAYER_LOG") ? QByteArray("warn") : qgetenv("PANERO_PLAYER_LOG");
        mpv_request_log_messages(m_handle, level.constData());
    }
    if (tracing() && qEnvironmentVariableIntValue("PANERO_PLAYER_STATS") == 1) {
        // measuring playback (the window tests, a problem report): what was shown and lost
        m_statsTimer.setInterval(2000);
        connect(&m_statsTimer, &QTimer::timeout, this, [this]() {
            if (m_loaded && !m_paused)
                traceStats("playing");
        });
        m_statsTimer.start();
    }
    // a window that is still open when the program quits (a quit signal, the session's
    // end) is never deleted: libmpv's threads went on drawing into a torn-down program
    // and broke its memory (a video in Quick View, the Wayland test)
    connect(qApp, &QCoreApplication::aboutToQuit, this, &PaneroMpv::end);
    static const bool waits = []() { // also for a window closed just before
        return bool(connect(qApp, &QCoreApplication::aboutToQuit, qApp, []() { waitForEndings(); }));
    }();
    Q_UNUSED(waits)
}

void PaneroMpv::traceStats(const char *when)
{
    if (!m_handle || !tracing())
        return;
    const auto number = [this](const char *name) -> long long {
        int64_t value = 0;
        return mpv_get_property(m_handle, name, MPV_FORMAT_INT64, &value) >= 0 ? static_cast<long long>(value) : -1;
    };
    double position = 0;
    double fps = 0;
    mpv_get_property(m_handle, "time-pos", MPV_FORMAT_DOUBLE, &position);
    mpv_get_property(m_handle, "estimated-vf-fps", MPV_FORMAT_DOUBLE, &fps);
    char *hwdec = mpv_get_property_string(m_handle, "hwdec-current");
    qInfo("ui: player stats %s at %.1f s: shown %d, dropped %lld, decoder dropped %lld, delayed %lld, mistimed %lld, fps %.1f, hwdec %s", when, position,
          m_framesShown.load(), number("frame-drop-count"), number("decoder-frame-drop-count"), number("vo-delayed-frame-count"),
          number("mistimed-frame-count"), fps, hwdec ? hwdec : "-");
    mpv_free(hwdec);
}

PaneroMpv::~PaneroMpv()
{
    if (!m_handle)
        return;
    mpv_set_wakeup_callback(m_handle, nullptr, nullptr);
    endCore(m_handle); // (the surfaces have freed their render contexts)
}

void PaneroMpv::end()
{
    if (!m_handle)
        return;
    m_statsTimer.stop();
    Q_EMIT ending(); // the surfaces free their render contexts (before the core ends)
    mpv_set_wakeup_callback(m_handle, nullptr, nullptr);
    mpv_handle *handle = m_handle;
    m_handle = nullptr;
    m_surfaceReady = false;
    endCore(handle);
    waitForEndings();
}

void PaneroMpv::wakeup(void *context)
{
    // on one of mpv's threads: one queued call at a time
    auto *self = static_cast<PaneroMpv *>(context);
    if (!self->m_wakePending.exchange(true))
        QMetaObject::invokeMethod(self, "drain", Qt::QueuedConnection);
}

void PaneroMpv::drain()
{
    m_wakePending = false;
    while (m_handle) {
        mpv_event *event = mpv_wait_event(m_handle, 0);
        if (event->event_id == MPV_EVENT_NONE)
            break;
        handle(event);
    }
}

QString PaneroMpv::text(const char *name) const
{
    char *value = mpv_get_property_string(m_handle, name);
    const QString text = value ? QString::fromUtf8(value) : QString();
    mpv_free(value);
    return text;
}

QString PaneroMpv::pathOf(const mpv_event_end_file *end) const
{
#if MPV_CLIENT_API_VERSION >= MPV_MAKE_VERSION(1, 108)
    // (it is no longer the file at hand when this is read)
    int64_t count = 0;
    mpv_get_property(m_handle, "playlist-count", MPV_FORMAT_INT64, &count);
    for (int64_t i = 0; i < count; ++i) {
        const QByteArray entry = "playlist/" + QByteArray::number(qint64(i));
        int64_t id = -1;
        if (mpv_get_property(m_handle, (entry + "/id").constData(), MPV_FORMAT_INT64, &id) >= 0 && id == end->playlist_entry_id)
            return text((entry + "/filename").constData());
    }
#else
    Q_UNUSED(end)
#endif
    return QString();
}

void PaneroMpv::handle(mpv_event *event)
{
    switch (event->event_id) {
    case MPV_EVENT_LOG_MESSAGE: {
        const auto *message = static_cast<mpv_event_log_message *>(event->data);
        qInfo("ui: player log %s %s: %s", message->level, message->prefix, qPrintable(QString::fromUtf8(message->text).trimmed()));
        return;
    }
    case MPV_EVENT_START_FILE:
        m_loaded = false;
        m_ended = false;
        m_startReported = false;
        m_error.clear();
        if (!m_loadTimer.isValid())
            m_loadTimer.start(); // moving on to the next file by itself
        emitChanged(false);
        return;
    case MPV_EVENT_FILE_LOADED: {
        m_path = text("path");
        m_loaded = true;
        if (tracing())
            qInfo("ui: player loaded %s", qPrintable(QFileInfo(m_path).fileName()));
        Q_EMIT fileChanged(m_path);
        emitChanged(false);
        return;
    }
    case MPV_EVENT_PLAYBACK_RESTART:
        if (tracing() && m_startReported) {
            // a seek or a frame step is done
            double at = 0;
            mpv_get_property(m_handle, "time-pos", MPV_FORMAT_DOUBLE, &at);
            qInfo("ui: player at %lld ms", static_cast<long long>(at * 1000));
        }
        if (!m_startReported) {
            m_startReported = true;
            const qint64 ms = m_loadTimer.isValid() ? m_loadTimer.elapsed() : 0;
            m_loadTimer.invalidate();
            if (tracing()) {
                qInfo("ui: player started in %lld ms", static_cast<long long>(ms));
                if (m_statsTimer.isActive())
                    traceStats("started");
            }
            Q_EMIT started(ms);
        }
        return;
    case MPV_EVENT_END_FILE: {
        const auto *end = static_cast<mpv_event_end_file *>(event->data);
        if (end && end->reason == MPV_END_FILE_REASON_ERROR) {
            m_error = QString::fromUtf8(mpv_error_string(end->error));
            m_loaded = false;
            m_loadTimer.invalidate();
            if (tracing())
                qInfo("ui: player failed: %s", qPrintable(m_error));
            Q_EMIT failed(pathOf(end), m_error);
            emitChanged(false);
        }
        return;
    }
    case MPV_EVENT_PROPERTY_CHANGE:
        break;
    default:
        return;
    }

    const auto *property = static_cast<mpv_event_property *>(event->data);
    const bool none = property->format == MPV_FORMAT_NONE || !property->data;
    const auto asDouble = [&]() {
        return none || property->format != MPV_FORMAT_DOUBLE ? 0.0 : *static_cast<double *>(property->data);
    };
    const auto asFlag = [&]() {
        return !none && property->format == MPV_FORMAT_FLAG && *static_cast<int *>(property->data);
    };
    const auto asInt = [&]() -> qint64 {
        return none || property->format != MPV_FORMAT_INT64 ? 0 : *static_cast<int64_t *>(property->data);
    };
    switch (event->reply_userdata) {
    case TimePos: {
        const qint64 position = qMax<qint64>(0, qint64(asDouble() * 1000));
        // paused, the position moves only by a seek or a frame step
        if (tracing() && m_paused && m_startReported && position != m_position)
            qInfo("ui: player at %lld ms", static_cast<long long>(position));
        m_position = position;
        emitChanged(true);
        return;
    }
    case Duration:
        m_duration = qMax<qint64>(0, qint64(asDouble() * 1000));
        break;
    case Pause:
        if (tracing() && m_paused != asFlag())
            qInfo("ui: player paused %d", int(asFlag()));
        m_paused = asFlag();
        if (m_paused && m_stepping) {
            // the step's frame: its position may come before this (while playing, not traced)
            m_stepping = false;
            double at = 0;
            if (mpv_get_property(m_handle, "time-pos", MPV_FORMAT_DOUBLE, &at) >= 0)
                m_position = qMax<qint64>(0, qint64(at * 1000));
            if (tracing())
                qInfo("ui: player at %lld ms", static_cast<long long>(m_position));
        }
        break;
    case Mute:
        m_muted = asFlag();
        break;
    case Volume:
        m_volume = none ? m_volume : qRound(asDouble());
        break;
    case Speed:
        m_speed = none ? 1.0 : asDouble();
        break;
    case EofReached: {
        const bool atEnd = asFlag();
        if (atEnd && !m_ended) {
            m_ended = true;
            if (tracing()) {
                qInfo("ui: player ended %s", qPrintable(QFileInfo(m_path).fileName()));
                if (m_statsTimer.isActive())
                    traceStats("ended");
            }
            emitChanged(false);
            Q_EMIT ended();
            return;
        }
        m_ended = atEnd;
        break;
    }
    case MediaTitle:
        m_title = none ? QString() : QString::fromUtf8(*static_cast<char **>(property->data));
        break;
    case DisplayWidth:
        m_videoSize.setWidth(int(asInt()));
        break;
    case DisplayHeight:
        m_videoSize.setHeight(int(asInt()));
        break;
    case PictureTurn: {
        // libmpv gives 0–359; a picture is turned in quarter turns
        const int turn = int(((asInt() % 360 + 360) % 360 + 45) / 90 % 4 * 90);
        if (turn != m_pictureTurn) {
            if (tracing())
                qInfo("ui: player picture turn %d", turn);
            m_pictureTurn = turn;
            Q_EMIT tracksChanged(); // the video's size as shown changes with it
        }
        break;
    }
    case TrackList: {
        m_tracks.clear();
        if (!none && property->format == MPV_FORMAT_NODE) {
            const auto *list = static_cast<mpv_node *>(property->data);
            if (list->format == MPV_FORMAT_NODE_ARRAY && list->u.list) {
                for (int i = 0; i < list->u.list->num; ++i) {
                    Track track;
                    forEachEntry(list->u.list->values[i], [&track](const char *key, const mpv_node &value) {
                        if (!std::strcmp(key, "id"))
                            track.id = int(nodeInt(value));
                        else if (!std::strcmp(key, "type"))
                            track.type = nodeString(value);
                        else if (!std::strcmp(key, "title"))
                            track.title = nodeString(value);
                        else if (!std::strcmp(key, "lang"))
                            track.language = nodeString(value);
                        else if (!std::strcmp(key, "codec"))
                            track.codec = nodeString(value);
                        else if (!std::strcmp(key, "external"))
                            track.external = nodeFlag(value);
                        else if (!std::strcmp(key, "selected"))
                            track.selected = nodeFlag(value);
                        else if (!std::strcmp(key, "albumart") || !std::strcmp(key, "image"))
                            track.picture = track.picture || nodeFlag(value);
                        else if (!std::strcmp(key, "demux-w"))
                            track.width = int(nodeInt(value));
                        else if (!std::strcmp(key, "demux-h"))
                            track.height = int(nodeInt(value));
                        else if (!std::strcmp(key, "demux-fps") && value.format == MPV_FORMAT_DOUBLE)
                            track.fps = value.u.double_;
                        else if (!std::strcmp(key, "demux-channel-count"))
                            track.channels = int(nodeInt(value));
                        else if (!std::strcmp(key, "demux-samplerate"))
                            track.sampleRate = int(nodeInt(value));
                    });
                    if (track.id > 0)
                        m_tracks.append(track);
                }
            }
        }
        Q_EMIT tracksChanged();
        break;
    }
    case ChapterList: {
        m_chapters.clear();
        if (!none && property->format == MPV_FORMAT_NODE) {
            const auto *list = static_cast<mpv_node *>(property->data);
            if (list->format == MPV_FORMAT_NODE_ARRAY && list->u.list) {
                for (int i = 0; i < list->u.list->num; ++i) {
                    Chapter chapter;
                    forEachEntry(list->u.list->values[i], [&chapter](const char *key, const mpv_node &value) {
                        if (!std::strcmp(key, "title"))
                            chapter.title = nodeString(value);
                        else if (!std::strcmp(key, "time") && value.format == MPV_FORMAT_DOUBLE)
                            chapter.start = qint64(value.u.double_ * 1000);
                    });
                    m_chapters.append(chapter);
                }
            }
        }
        Q_EMIT tracksChanged();
        break;
    }
    default:
        return;
    }
    emitChanged(false);
}

void PaneroMpv::emitChanged(bool positionOnly)
{
    // the position comes with every frame: reported at most every m_positionInterval ms
    if (positionOnly && m_lastPosition.isValid() && m_lastPosition.elapsed() < m_positionInterval) {
        if (!m_positionTimer.isActive())
            m_positionTimer.start(int(m_positionInterval - m_lastPosition.elapsed()));
        return;
    }
    m_positionTimer.stop();
    m_lastPosition.start();
    Q_EMIT changed();
}

PaneroMediaView::State PaneroMpv::state() const
{
    PaneroMediaView::State state;
    state.position = m_position;
    state.duration = m_duration;
    state.loaded = m_loaded;
    state.paused = m_paused;
    state.muted = m_muted;
    state.ended = m_ended;
    state.error = m_error;
    for (const Track &track : m_tracks)
        state.video = state.video || (track.type == QLatin1String("video") && track.selected && !track.picture);
    return state;
}

void PaneroMpv::setSurfaceReady(bool ready)
{
    m_surfaceReady = ready;
    if (ready)
        startPending();
}

void PaneroMpv::startPending()
{
    if (m_pending.isEmpty() || !m_surfaceReady)
        return;
    const QString path = m_pending;
    m_pending.clear();
    load(path, m_pendingStart, m_pendingPlay);
}

void PaneroMpv::load(const QString &path, qint64 start, bool play)
{
    if (!m_handle)
        return;
    m_loadTimer.start();
    m_error.clear();
    m_ended = false;
    m_loaded = false;
    m_position = start;
    if (!m_surfaceReady) {
        m_pending = path;
        m_pendingStart = start;
        m_pendingPlay = play;
        return;
    }
    setFlag("pause", !play);
    // loadfile with named arguments: the same on libmpv 0.37 and later
    const QByteArray name("loadfile");
    const QByteArray url = path.toUtf8();
    const QByteArray flags("replace");
    const QByteArray startText = QByteArray::number(double(start) / 1000.0, 'f', 3);
    mpv_node optionValues[1] = {stringNode(startText)};
    char *optionKeys[1] = {const_cast<char *>("start")};
    mpv_node_list optionList{1, optionValues, optionKeys};
    mpv_node options;
    options.format = MPV_FORMAT_NODE_MAP;
    options.u.list = &optionList;
    mpv_node values[4] = {stringNode(name), stringNode(url), stringNode(flags), options};
    char *keys[4] = {const_cast<char *>("name"), const_cast<char *>("url"), const_cast<char *>("flags"), const_cast<char *>("options")};
    mpv_node_list list{4, values, keys};
    mpv_node command;
    command.format = MPV_FORMAT_NODE_MAP;
    command.u.list = &list;
    if (mpv_command_node_async(m_handle, 0, &command) < 0) {
        // without per-file options: the start through the property
        setDouble("start", double(start) / 1000.0);
        this->command({QStringLiteral("loadfile"), path, QStringLiteral("replace")});
    }
}

void PaneroMpv::setNext(const QString &path)
{
    if (!m_handle)
        return;
    // the playlist is the current file and at most one after it
    command({QStringLiteral("playlist-clear")});
    if (!path.isEmpty())
        command({QStringLiteral("loadfile"), path, QStringLiteral("append")});
}

void PaneroMpv::stop()
{
    m_pending.clear();
    m_loaded = false;
    m_path.clear();
    command({QStringLiteral("stop")});
}

void PaneroMpv::setPaused(bool paused)
{
    if (!paused && m_ended) {
        // play after the end: from the start
        seek(0, true);
    }
    setFlag("pause", paused);
}

void PaneroMpv::seek(qint64 ms, bool exact)
{
    command({QStringLiteral("seek"), QString::number(double(qMax<qint64>(0, ms)) / 1000.0, 'f', 3), exact ? QStringLiteral("absolute+exact")
                                                                                                    : QStringLiteral("absolute+keyframes")});
}

void PaneroMpv::seekBy(qint64 ms)
{
    command({QStringLiteral("seek"), QString::number(double(ms) / 1000.0, 'f', 3), QStringLiteral("relative+exact")});
}

void PaneroMpv::frameStep(bool forward)
{
    m_stepping = forward;
    command({forward ? QStringLiteral("frame-step") : QStringLiteral("frame-back-step")});
}

void PaneroMpv::setMuted(bool muted)
{
    setFlag("mute", muted);
}

void PaneroMpv::setVolume(int volume)
{
    setDouble("volume", qBound(0, volume, 130));
}

void PaneroMpv::setSpeed(double speed)
{
    setDouble("speed", qBound(0.25, speed, 4.0));
}

void PaneroMpv::setTrack(const QString &type, int id)
{
    if (!m_handle)
        return;
    const QByteArray property = type == QLatin1String("sub") ? "sid" : type == QLatin1String("video") ? "vid" : "aid";
    const QByteArray value = id > 0 ? QByteArray::number(id) : QByteArray("no");
    mpv_set_property_string(m_handle, property.constData(), value.constData());
}

void PaneroMpv::setSubtitleScale(double scale)
{
    setDouble("sub-scale", qBound(0.5, scale, 3.0));
}

void PaneroMpv::setSubtitlePosition(int percent)
{
    if (m_handle)
        mpv_set_property_string(m_handle, "sub-pos", QByteArray::number(qBound(0, percent, 100)).constData());
}

void PaneroMpv::setRepeat(bool repeat)
{
    if (m_handle)
        mpv_set_property_string(m_handle, "loop-file", repeat ? "inf" : "no");
}

QImage PaneroMpv::currentFrame() const
{
    if (!m_handle || !state().video)
        return QImage();
    // "video": the frame at the video's own size, without subtitles
    const char *arguments[] = {"screenshot-raw", "video", nullptr};
    mpv_node result;
    if (mpv_command_ret(m_handle, arguments, &result) < 0)
        return QImage();
    qint64 width = 0;
    qint64 height = 0;
    qint64 stride = 0;
    QString format;
    const mpv_byte_array *data = nullptr;
    forEachEntry(result, [&](const char *key, const mpv_node &value) {
        if (!std::strcmp(key, "w"))
            width = nodeInt(value);
        else if (!std::strcmp(key, "h"))
            height = nodeInt(value);
        else if (!std::strcmp(key, "stride"))
            stride = nodeInt(value);
        else if (!std::strcmp(key, "format"))
            format = nodeString(value);
        else if (!std::strcmp(key, "data") && value.format == MPV_FORMAT_BYTE_ARRAY)
            data = value.u.ba;
    });
    QImage image;
    // bgr0: B, G, R, padding in memory, which is QImage's RGB32 on little-endian machines
    if (data && width > 0 && height > 0 && stride >= width * 4 && qint64(data->size) >= stride * height
        && format == QLatin1String(frameFormat())) {
        image = opaqueFrame(static_cast<const uchar *>(data->data), QSize(int(width), int(height)), stride);
    }
    mpv_free_node_contents(&result);
    // libmpv's frame is not turned when the surface turns the picture
    if (m_surfaceTurns && m_pictureTurn && !image.isNull())
        image = image.transformed(QTransform().rotate(m_pictureTurn));
    return image;
}

QImage PaneroMpv::opaqueFrame(const uchar *data, const QSize &size, qsizetype stride)
{
    QImage image(size, QImage::Format_RGB32);
    for (int y = 0; y < size.height(); ++y) {
        const auto *from = reinterpret_cast<const quint32 *>(data + y * stride);
        auto *to = reinterpret_cast<quint32 *>(image.scanLine(y));
        for (int x = 0; x < size.width(); ++x)
            to[x] = from[x] | 0xff000000u;
    }
    return image;
}

const char *PaneroMpv::frameFormat()
{
#if Q_BYTE_ORDER == Q_LITTLE_ENDIAN
    return "bgr0";
#else
    return "0rgb";
#endif
}

void PaneroMpv::setSurfaceTurnsPicture(bool turns)
{
    if (!m_handle || turns == m_surfaceTurns)
        return;
    m_surfaceTurns = turns;
    // "no": libmpv ignores the file's turn (its default "0" follows it)
    mpv_set_property_string(m_handle, "video-rotate", turns ? "no" : "0");
}

void PaneroMpv::command(const QStringList &arguments)
{
    if (!m_handle)
        return;
    QVector<QByteArray> storage;
    storage.reserve(arguments.size());
    QVector<const char *> pointers;
    for (const QString &argument : arguments) {
        storage.append(argument.toUtf8());
        pointers.append(storage.last().constData());
    }
    pointers.append(nullptr);
    mpv_command_async(m_handle, 0, pointers.data());
}

void PaneroMpv::setFlag(const char *name, bool value)
{
    if (!m_handle)
        return;
    int flag = value ? 1 : 0;
    mpv_set_property(m_handle, name, MPV_FORMAT_FLAG, &flag);
}

void PaneroMpv::setDouble(const char *name, double value)
{
    if (!m_handle)
        return;
    mpv_set_property(m_handle, name, MPV_FORMAT_DOUBLE, &value);
}

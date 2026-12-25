/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Panero Player's data parts (Phase 27): reading a file's length, tags and a
// frame, the folder as playlist, and the kept places in long files.

#include "paneromediaplaylist.h"
#include "paneromediaprobe.h"
#include "paneroresumestore.h"
#include "../app/FileSystem/paneroslowpaths.h"

#include <QDataStream>
#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

namespace
{
QByteArray chunk(const QByteArray &id, const QByteArray &data)
{
    QByteArray out = id;
    QDataStream stream(&out, QIODevice::Append);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream << quint32(data.size());
    out += data;
    if (data.size() % 2)
        out += '\0';
    return out;
}

QByteArray infoTag(const QByteArray &id, const QByteArray &text)
{
    return chunk(id, text + '\0');
}

/// A mono 16-bit WAV of @p ms milliseconds, with RIFF INFO tags.
bool writeWav(const QString &path, int ms, const QByteArray &title = QByteArray(), const QByteArray &artist = QByteArray())
{
    const quint32 rate = 8000;
    QByteArray format;
    {
        QDataStream stream(&format, QIODevice::WriteOnly);
        stream.setByteOrder(QDataStream::LittleEndian);
        stream << quint16(1) << quint16(1) << rate << quint32(rate * 2) << quint16(2) << quint16(16);
    }
    QByteArray samples;
    {
        QDataStream stream(&samples, QIODevice::WriteOnly);
        stream.setByteOrder(QDataStream::LittleEndian);
        const int count = int(rate) * ms / 1000;
        for (int i = 0; i < count; ++i)
            stream << qint16(8000 * std::sin(i * 2 * M_PI * 440 / rate));
    }
    QByteArray body = "WAVE" + chunk("fmt ", format) + chunk("data", samples);
    if (!title.isEmpty() || !artist.isEmpty()) {
        QByteArray info = "INFO";
        if (!title.isEmpty())
            info += infoTag("INAM", title);
        if (!artist.isEmpty())
            info += infoTag("IART", artist);
        body += chunk("LIST", info);
    }
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(chunk("RIFF", body)) > 0;
}

bool touch(const QString &path, const QByteArray &data = "x")
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QString fixture(const QString &name)
{
    const QString path = QStringLiteral(PANERO_FIXTURES_DIR "/") + name;
    return QFileInfo::exists(path) ? path : QString();
}
}

class PaneroPlayerDataTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void probeReadsAudioAndTags();
    void probeReadsAVideoFrame();
    void probeReadsTheFixtures_data();
    void probeReadsTheFixtures();
    void probeRefusesWhatIsNotMedia();
    void probeReadsAnAlbum();
    void frameAtIsTheKeyFrameBefore();
    void frameAtIsTurnedAsThePlayerShowsIt();
    void playlistIsTheFolderInNaturalOrder();
    void playlistOfSeveralFilesIsThoseFiles();
    void namedPlaylistReadsNothing();
    void resumeKeepsOnlyLongFiles();
    void resumeRemembersAndForgets();
    void resumeAsksNothingOfACloudDrive();
    void resumeKeepsTheNewestFiles();
};

void PaneroPlayerDataTest::probeReadsAudioAndTags()
{
    QTemporaryDir dir;
    // a colon in the name must not be taken for a protocol
    const QString path = dir.filePath(QStringLiteral("Track 1: Tone.wav"));
    QVERIFY(writeWav(path, 2000, "Morning Tone", "Panero Test"));
    const PaneroMediaProvider::Probe probe = PaneroMediaProbe::probe(path, 128);
    QVERIFY2(probe.error.isEmpty(), qPrintable(probe.error));
    QVERIFY(qAbs(probe.duration - 2000) < 50);
    QVERIFY(!probe.video);
    QVERIFY(probe.frame.isNull()); // no picture in the file
    QCOMPARE(probe.title, QStringLiteral("Morning Tone"));
    QCOMPARE(probe.artist, QStringLiteral("Panero Test"));
}

void PaneroPlayerDataTest::probeReadsAVideoFrame()
{
    const QString path = fixture(QStringLiteral("video/clip-h264.mp4"));
    if (path.isEmpty())
        QSKIP("no video fixtures (dev/scripts/make-fixtures.sh)");
    const PaneroMediaProvider::Probe probe = PaneroMediaProbe::probe(path, 160);
    QVERIFY2(probe.error.isEmpty(), qPrintable(probe.error));
    QVERIFY(probe.video);
    QCOMPARE(probe.size, QSize(640, 360));
    QVERIFY(qAbs(probe.duration - 5000) < 300);
    QCOMPARE(probe.frame.size(), QSize(160, 90));
    // the test pattern: not a blank frame
    int dark = 0;
    int light = 0;
    for (int y = 0; y < probe.frame.height(); y += 4) {
        for (int x = 0; x < probe.frame.width(); x += 4)
            qGray(probe.frame.pixel(x, y)) < 64 ? ++dark : ++light;
    }
    QVERIFY(dark > 0 && light > 0);
    // without a frame side, no frame is decoded
    QVERIFY(PaneroMediaProbe::probe(path, 0).frame.isNull());
}

void PaneroPlayerDataTest::probeReadsTheFixtures_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("video");
    QTest::newRow("webm") << QStringLiteral("video/clip-vp8.webm") << true;
    QTest::newRow("mkv") << QStringLiteral("video/clip-h264.mkv") << true;
    QTest::newRow("ogg") << QStringLiteral("audio/tone.ogg") << false;
    QTest::newRow("mp3") << QStringLiteral("audio/tone.mp3") << false;
    QTest::newRow("opus") << QStringLiteral("audio/tone.opus") << false;
    QTest::newRow("flac") << QStringLiteral("audio/tone.flac") << false;
}

void PaneroPlayerDataTest::probeReadsTheFixtures()
{
    QFETCH(QString, name);
    QFETCH(bool, video);
    const QString path = fixture(name);
    if (path.isEmpty())
        QSKIP("fixture missing (dev/scripts/make-fixtures.sh)");
    const PaneroMediaProvider::Probe probe = PaneroMediaProbe::probe(path, 96);
    QVERIFY2(probe.error.isEmpty(), qPrintable(probe.error));
    QCOMPARE(probe.video, video);
    // about 5 s; the encoders cut the tone differently (Opus: 4.6 s, as ffprobe reads it)
    QVERIFY2(probe.duration > 4500 && probe.duration < 5300, qPrintable(QString::number(probe.duration)));
    QCOMPARE(!probe.frame.isNull(), video);
}

void PaneroPlayerDataTest::probeRefusesWhatIsNotMedia()
{
    QTemporaryDir dir;
    QCOMPARE(PaneroMediaProbe::probe(dir.filePath(QStringLiteral("missing.mp4")), 64).error, QStringLiteral("open"));
    QCOMPARE(PaneroMediaProbe::probe(dir.path(), 64).error, QStringLiteral("open"));
    const QString text = dir.filePath(QStringLiteral("notes.mp4"));
    QVERIFY(touch(text, QByteArray(4000, 'a')));
    const PaneroMediaProvider::Probe probe = PaneroMediaProbe::probe(text, 64);
    QVERIFY(!probe.error.isEmpty());
    QVERIFY(probe.frame.isNull());
    // a playlist naming a network address is never followed
    const QString list = dir.filePath(QStringLiteral("list.m3u8"));
    QVERIFY(touch(list, "#EXTM3U\n#EXTINF:1,\nhttp://127.0.0.1:9/never.mp3\n"));
    QVERIFY(!PaneroMediaProbe::probe(list, 64).error.isEmpty());
}

void PaneroPlayerDataTest::probeReadsAnAlbum()
{
    const QString first = fixture(QStringLiteral("player/album/01 Morning.mp3"));
    const QString second = fixture(QStringLiteral("player/album/02 Noon.mp3"));
    if (first.isEmpty() || second.isEmpty())
        QSKIP("no album fixtures (dev/scripts/make-fixtures.sh with ffmpeg)");
    // the embedded cover (SMPTE bars, 320 × 320), not the folder's
    const PaneroMediaProvider::Probe morning = PaneroMediaProbe::probe(first, 100);
    QVERIFY2(morning.error.isEmpty(), qPrintable(morning.error));
    QCOMPARE(morning.title, QStringLiteral("Morning"));
    QCOMPARE(morning.artist, QStringLiteral("Panero Test"));
    QCOMPARE(morning.album, QStringLiteral("Fixtures"));
    QVERIFY(!morning.video); // a cover is not a video
    QCOMPARE(morning.frame.size(), QSize(100, 100));
    QVERIFY(morning.duration > 2800 && morning.duration < 3300);
    // no cover inside: the folder's cover.jpg (300 × 300)
    const PaneroMediaProvider::Probe noon = PaneroMediaProbe::probe(second, 150);
    QCOMPARE(noon.title, QStringLiteral("Noon"));
    QCOMPARE(noon.frame.size(), QSize(150, 150));
    QCOMPARE(PaneroMediaProbe::folderCover(QFileInfo(second).absolutePath()), QFileInfo(second).absolutePath() + QStringLiteral("/cover.jpg"));
    // without a frame side neither cover is read
    QVERIFY(PaneroMediaProbe::probe(second, 0).frame.isNull());
    QTemporaryDir empty;
    QCOMPARE(PaneroMediaProbe::folderCover(empty.path()), QString());
}

void PaneroPlayerDataTest::frameAtIsTheKeyFrameBefore()
{
    const QString path = fixture(QStringLiteral("player/long.mp4"));
    if (path.isEmpty())
        QSKIP("no long video fixture (dev/scripts/make-fixtures.sh with ffmpeg)");
    QElapsedTimer timer;
    timer.start();
    const QImage start = PaneroMediaProbe::frameAt(path, 0, 160);
    const QImage middle = PaneroMediaProbe::frameAt(path, 180000, 160);
    QCOMPARE(start.size(), QSize(160, 90));
    QCOMPARE(middle.size(), QSize(160, 90));
    QVERIFY(start != middle); // testsrc2 moves
    // the seek bar's previews come from a worker, but must not take long
    QVERIFY2(timer.elapsed() < 2000, qPrintable(QString::number(timer.elapsed())));
    QVERIFY(PaneroMediaProbe::frameAt(fixture(QStringLiteral("player/album/02 Noon.mp3")), 1000, 160).isNull());
}

/// The seek bar's preview of an upright phone video stands upright (review 7-8).
void PaneroPlayerDataTest::frameAtIsTurnedAsThePlayerShowsIt()
{
    const QString path = fixture(QStringLiteral("player/keyframes-turned.mp4"));
    if (path.isEmpty())
        QSKIP("no turned video fixture (dev/scripts/make-fixtures.sh with ffmpeg)");
    const QSize shown = PaneroMediaProbe::probe(path, 0).size;
    QVERIFY(shown.height() > shown.width());
    const QImage frame = PaneroMediaProbe::frameAt(path, 2000, 160);
    QVERIFY(!frame.isNull());
    QVERIFY2(frame.height() > frame.width(), qPrintable(QStringLiteral("%1 x %2").arg(frame.width()).arg(frame.height())));
    // the same way round as the strip's picture
    const QImage known = PaneroMediaProbe::probe(path, 160).frame;
    QCOMPARE(frame.size(), known.size());
}

void PaneroPlayerDataTest::playlistIsTheFolderInNaturalOrder()
{
    QTemporaryDir dir;
    for (const char *name : {"Clip 10.mp4", "Clip 2.mp4", "song.MP3", "notes.txt", "list.m3u", "cover.jpg", "b.webm"})
        QVERIFY(touch(dir.filePath(QString::fromLatin1(name))));
    QDir(dir.path()).mkdir(QStringLiteral("Clip 3.mp4")); // a folder, not a file
    const QStringList files = PaneroMediaPlaylist::folderFiles(dir.path());
    QStringList names;
    for (const QString &file : files)
        names.append(QFileInfo(file).fileName());
    QCOMPARE(names, QStringList({QStringLiteral("b.webm"), QStringLiteral("Clip 2.mp4"), QStringLiteral("Clip 10.mp4"), QStringLiteral("song.MP3")}));
    QVERIFY(PaneroMediaPlaylist::isAudio(dir.filePath(QStringLiteral("song.MP3"))));
    QVERIFY(!PaneroMediaPlaylist::isAudio(dir.filePath(QStringLiteral("b.webm"))));

    PaneroMediaPlaylist list({dir.filePath(QStringLiteral("Clip 10.mp4"))});
    QCOMPARE(list.count(), 4);
    QCOMPARE(list.index(), 2);
    QVERIFY(list.hasPrevious() && list.hasNext());
    QVERIFY(list.next());
    QCOMPARE(QFileInfo(list.current()).fileName(), QStringLiteral("song.MP3"));
    QVERIFY(!list.next()); // no wrapping
    list.removeCurrent();
    QCOMPARE(QFileInfo(list.current()).fileName(), QStringLiteral("Clip 10.mp4"));
    QVERIFY(list.select(dir.filePath(QStringLiteral("b.webm"))));
    QVERIFY(!list.previous());
    QVERIFY(!list.select(dir.filePath(QStringLiteral("notes.txt"))));
}

void PaneroPlayerDataTest::namedPlaylistReadsNothing()
{
    // the window's first list: the paths as given, even ones that do not exist
    // (a stopped cloud drive would hold any check); the worker's list follows
    const QString drive = QDir::rootPath() + QStringLiteral("nonexistent-panero/drive");
    const QString missing = drive + QStringLiteral("/../drive/clip.mp4");
    PaneroMediaPlaylist list = PaneroMediaPlaylist::named({missing, drive + QStringLiteral("/song.mp3"), missing});
    QCOMPARE(list.files(), QStringList({drive + QStringLiteral("/clip.mp4"), drive + QStringLiteral("/song.mp3")}));
    QCOMPARE(list.index(), 0);
    QCOMPARE(PaneroMediaPlaylist::named({}).count(), 0);
    QCOMPARE(PaneroMediaPlaylist(QStringList({missing})).count(), 0);
}

void PaneroPlayerDataTest::playlistOfSeveralFilesIsThoseFiles()
{
    QTemporaryDir dir;
    for (const char *name : {"a.mp4", "b.mp4", "c.mp4"})
        QVERIFY(touch(dir.filePath(QString::fromLatin1(name))));
    PaneroMediaPlaylist list({dir.filePath(QStringLiteral("c.mp4")), dir.filePath(QStringLiteral("a.mp4")), dir.filePath(QStringLiteral("gone.mp4"))});
    QCOMPARE(list.count(), 2);
    QCOMPARE(QFileInfo(list.current()).fileName(), QStringLiteral("c.mp4"));
    QVERIFY(list.next());
    QCOMPARE(QFileInfo(list.current()).fileName(), QStringLiteral("a.mp4"));
    QCOMPARE(PaneroMediaPlaylist().current(), QString());
}

void PaneroPlayerDataTest::resumeKeepsOnlyLongFiles()
{
    const qint64 minute = 60 * 1000;
    QVERIFY(!PaneroResumeStore::worthKeeping(2 * minute, 4 * minute)); // short file
    QVERIFY(!PaneroResumeStore::worthKeeping(5 * 1000, 30 * minute)); // at the start
    QVERIFY(PaneroResumeStore::worthKeeping(12 * minute, 30 * minute));
    QVERIFY(!PaneroResumeStore::worthKeeping(30 * minute - 10 * 1000, 30 * minute)); // at the end
    QVERIFY(!PaneroResumeStore::worthKeeping(118 * minute, 120 * minute)); // the last 2 %
    QVERIFY(PaneroResumeStore::worthKeeping(116 * minute, 120 * minute));
}

void PaneroPlayerDataTest::resumeRemembersAndForgets()
{
    QTemporaryDir dir;
    const QString store = dir.filePath(QStringLiteral("data/positions.json"));
    const QString film = dir.filePath(QStringLiteral("film.mkv"));
    QVERIFY(touch(film, "film"));
    const qint64 length = 40 * 60 * 1000;
    {
        PaneroResumeStore positions(store);
        QCOMPARE(positions.position(film), qint64(0));
        positions.remember(film, 760000, length);
        QCOMPARE(positions.position(film), qint64(760000));
    }
    QVERIFY(QFileInfo::exists(store));
#ifndef Q_OS_WIN // (its rights are those of the folder: the user's profile)
    QCOMPARE(QFile(store).permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther | QFileDevice::WriteGroup | QFileDevice::WriteOther),
             QFileDevice::Permissions());
#endif
    {
        PaneroResumeStore positions(store); // read back
        QCOMPARE(positions.position(film), qint64(760000));
        positions.remember(film, length - 5000, length); // watched to the end
        QCOMPARE(positions.position(film), qint64(0));
    }
    PaneroResumeStore positions(store);
    QCOMPARE(positions.position(film), qint64(0));
    positions.remember(film, 900000, length);
    // another file under the same name: its place does not apply
    QVERIFY(touch(film, "a different film"));
    QCOMPARE(positions.position(film), qint64(0));
    // a damaged store is an empty one
    QVERIFY(touch(store, "{not json"));
    QCOMPARE(PaneroResumeStore(store).position(film), qint64(0));
}

/// On a cloud drive the file is not asked for its size and date: that could take for ever (review 7-5).
void PaneroPlayerDataTest::resumeAsksNothingOfACloudDrive()
{
    QTemporaryDir dir;
    const QString store = dir.filePath(QStringLiteral("positions.json"));
    // (a drive that does not answer: here, one that is not there)
    const QString film = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/panero/mounts/Away/film.mkv");
    QVERIFY(PaneroSlowPaths::isSlowPath(film));
    {
        PaneroResumeStore positions(store);
        positions.remember(film, 760000, 40 * 60 * 1000);
        QCOMPARE(positions.position(film), qint64(760000));
    }
    QCOMPARE(PaneroResumeStore(store).position(film), qint64(760000));
}

void PaneroPlayerDataTest::resumeKeepsTheNewestFiles()
{
    QTemporaryDir dir;
    const QString store = dir.filePath(QStringLiteral("positions.json"));
    PaneroResumeStore positions(store);
    const qint64 length = 60 * 60 * 1000;
    const int count = PaneroResumeStore::MaximumFiles + 3;
    for (int i = 0; i < count; ++i) {
        const QString file = dir.filePath(QStringLiteral("film %1.mkv").arg(i));
        QVERIFY(touch(file));
        positions.remember(file, 100000 + i, length);
        QTest::qWait(1); // a different time for each
    }
    PaneroResumeStore again(store);
    QCOMPARE(again.position(dir.filePath(QStringLiteral("film 0.mkv"))), qint64(0));
    QCOMPARE(again.position(dir.filePath(QStringLiteral("film 2.mkv"))), qint64(0));
    QCOMPARE(again.position(dir.filePath(QStringLiteral("film 3.mkv"))), qint64(100003));
    QCOMPARE(again.position(dir.filePath(QStringLiteral("film %1.mkv").arg(count - 1))), qint64(100000 + count - 1));
}

QTEST_GUILESS_MAIN(PaneroPlayerDataTest)

#include "paneroplayerdatatest.moc"

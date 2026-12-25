/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Trim's cut (MED-3, D-057 M2): key frames, snapping, the copy without
// re-encoding, the helper's answers. The fixtures come from
// dev/scripts/make-fixtures.sh (ffmpeg); ffprobe checks the clips.

#include "panerotrimcut.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class PaneroTrimCutTest : public QObject
{
    Q_OBJECT

private:
    static QString fixture(const QString &name)
    {
        return QStringLiteral(PANERO_FIXTURES_DIR "/player/") + name;
    }
    /// ffprobe's view of @p path: streams (with side data) and the format.
    static QJsonObject probe(const QString &path, const QStringList &more = {})
    {
        QProcess ffprobe;
        ffprobe.start(QStringLiteral("ffprobe"),
                      QStringList{QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-of"), QStringLiteral("json"),
                                  QStringLiteral("-show_streams"), QStringLiteral("-show_format")}
                          + more + QStringList{path});
        if (!ffprobe.waitForFinished(20000))
            return QJsonObject();
        return QJsonDocument::fromJson(ffprobe.readAllStandardOutput()).object();
    }
    static QJsonObject stream(const QJsonObject &probed, const QString &type)
    {
        for (const QJsonValue &value : probed.value(QStringLiteral("streams")).toArray())
            if (value.toObject().value(QStringLiteral("codec_type")).toString() == type)
                return value.toObject();
        return QJsonObject();
    }
    static int rotation(const QJsonObject &video)
    {
        for (const QJsonValue &value : video.value(QStringLiteral("side_data_list")).toArray())
            if (value.toObject().contains(QStringLiteral("rotation")))
                return value.toObject().value(QStringLiteral("rotation")).toInt();
        return 0;
    }

    QTemporaryDir m_dir;

private Q_SLOTS:
    void initTestCase()
    {
        if (!QFile::exists(fixture(QStringLiteral("keyframes.mp4"))))
            QSKIP("player/keyframes.mp4 missing: run dev/scripts/make-fixtures.sh (needs ffmpeg)");
        if (QStandardPaths::findExecutable(QStringLiteral("ffprobe")).isEmpty())
            QSKIP("ffprobe missing");
        QVERIFY(m_dir.isValid());
    }

    void findsTheKeyFrames()
    {
        // a key frame every second
        PaneroTrimCut::KeyFrames frames = PaneroTrimCut::keyFramesAround(fixture(QStringLiteral("keyframes.mp4")), 2400);
        QVERIFY2(frames.error.isEmpty(), qPrintable(frames.error));
        QCOMPARE(frames.before, 2000);
        QCOMPARE(frames.after, 3000);
        QVERIFY(qAbs(frames.duration - 10000) < 100);
        frames = PaneroTrimCut::keyFramesAround(fixture(QStringLiteral("keyframes.mp4")), 3000);
        QCOMPARE(frames.before, 3000);
        QCOMPARE(frames.after, 4000);
        frames = PaneroTrimCut::keyFramesAround(fixture(QStringLiteral("keyframes.mp4")), 0);
        QCOMPARE(frames.before, 0);
        QCOMPARE(frames.after, 1000);
        frames = PaneroTrimCut::keyFramesAround(fixture(QStringLiteral("keyframes.mp4")), 9600);
        QCOMPARE(frames.before, 9000);
        QCOMPARE(frames.after, -1);
        // Matroska has its own index (ffmpeg's copy moved the video 23 ms: the sound's priming)
        frames = PaneroTrimCut::keyFramesAround(fixture(QStringLiteral("keyframes.mkv")), 5300);
        QVERIFY(qAbs(frames.before - 5000) < 40);
        QCOMPARE(frames.after - frames.before, 1000);
    }

    void snapsToTheNearest()
    {
        PaneroTrimCut::KeyFrames frames;
        frames.before = 2000;
        frames.after = 3000;
        QCOMPARE(PaneroTrimCut::snappedStart(frames, 2400, 8000), 2000);
        QCOMPARE(PaneroTrimCut::snappedStart(frames, 2600, 8000), 3000);
        // the one after would leave nothing to keep
        QCOMPARE(PaneroTrimCut::snappedStart(frames, 2600, 3050), 2000);
        frames.before = -1;
        QCOMPARE(PaneroTrimCut::snappedStart(frames, 100, 8000), 3000);
        frames.after = -1;
        QCOMPARE(PaneroTrimCut::snappedStart(frames, 100, 8000), -1);
    }

    void cutsWithoutReencoding_data()
    {
        QTest::addColumn<QString>("source");
        QTest::addColumn<QString>("suffix");
        QTest::newRow("mp4") << QStringLiteral("keyframes.mp4") << QStringLiteral("mp4");
        QTest::newRow("mkv") << QStringLiteral("keyframes.mkv") << QStringLiteral("mkv");
    }
    void cutsWithoutReencoding()
    {
        QFETCH(QString, source);
        QFETCH(QString, suffix);
        const QString target = m_dir.filePath(QStringLiteral("clip.") + suffix);
        // the start as Trim gives it: a key frame of the file
        const qint64 key = PaneroTrimCut::keyFramesAround(fixture(source), 2100).before;
        QVERIFY(qAbs(key - 2000) < 40);
        QList<int> steps;
        const PaneroTrimCut::Clip clip = PaneroTrimCut::cut(fixture(source), key, key + 3500, target, [&steps](int percent) {
            steps << percent;
            return true;
        });
        QVERIFY2(clip.error.isEmpty(), qPrintable(clip.error + QLatin1Char(' ') + clip.detail));
        QCOMPARE(clip.start, key);
        QCOMPARE(clip.streams, 2);
        QVERIFY(qAbs(clip.duration - 3500) < 120);
        QVERIFY(!steps.isEmpty());
        QCOMPARE(steps.last(), 100);

        const PaneroTrimCut::Clip back = PaneroTrimCut::inspect(target);
        QVERIFY(back.error.isEmpty());
        QVERIFY2(qAbs(back.duration - 3500) < 150, qPrintable(QString::number(back.duration)));

        // the same codecs, sizes and date; it starts with a key frame at 0
        const QJsonObject original = probe(fixture(source));
        const QJsonObject probed = probe(target);
        for (const QString &type : {QStringLiteral("video"), QStringLiteral("audio")}) {
            QCOMPARE(stream(probed, type).value(QStringLiteral("codec_name")), stream(original, type).value(QStringLiteral("codec_name")));
        }
        QCOMPARE(stream(probed, QStringLiteral("video")).value(QStringLiteral("width")).toInt(), 320);
        if (suffix == QLatin1String("mp4"))
            QCOMPARE(probed.value(QStringLiteral("format")).toObject().value(QStringLiteral("tags")).toObject().value(QStringLiteral("creation_time")).toString(),
                     QStringLiteral("2026-07-12T10:30:00.000000Z"));
        QProcess frames;
        frames.start(QStringLiteral("ffprobe"),
                     {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-select_streams"), QStringLiteral("v"), QStringLiteral("-show_entries"),
                      QStringLiteral("packet=pts_time,flags"), QStringLiteral("-of"), QStringLiteral("csv=p=0"), target});
        QVERIFY(frames.waitForFinished(20000));
        const QStringList lines = QString::fromUtf8(frames.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        QVERIFY(lines.size() >= 100 && lines.size() <= 106); // 3.5 s at 30 fps
        QVERIFY2(lines.first().contains(QLatin1Char('K')), qPrintable(lines.first()));
        bool ok = false;
        double first = 1e9;
        for (const QString &line : lines)
            first = qMin(first, line.section(QLatin1Char(','), 0, 0).toDouble(&ok));
        QVERIFY2(first < 0.2, qPrintable(QString::number(first)));
    }

    void startsAtTheKeyFrameBefore()
    {
        // a start between key frames: the clip begins at the one before
        const QString target = m_dir.filePath(QStringLiteral("between.mp4"));
        const PaneroTrimCut::Clip clip = PaneroTrimCut::cut(fixture(QStringLiteral("keyframes.mp4")), 2400, 4000, target, {});
        QVERIFY(clip.error.isEmpty());
        QCOMPARE(clip.start, 2000);
        QVERIFY(qAbs(PaneroTrimCut::inspect(target).duration - 2000) < 150);
        // an end past the file: the clip ends with the file
        const QString tail = m_dir.filePath(QStringLiteral("tail.mp4"));
        const PaneroTrimCut::Clip rest = PaneroTrimCut::cut(fixture(QStringLiteral("keyframes.mp4")), 8000, 60000, tail, {});
        QVERIFY(rest.error.isEmpty());
        QVERIFY(qAbs(PaneroTrimCut::inspect(tail).duration - 2000) < 150);
    }

    void keepsTheTurn()
    {
        const QString target = m_dir.filePath(QStringLiteral("turned.mp4"));
        const PaneroTrimCut::Clip clip = PaneroTrimCut::cut(fixture(QStringLiteral("keyframes-turned.mp4")), 1000, 3000, target, {});
        QVERIFY(clip.error.isEmpty());
        const int turn = rotation(stream(probe(fixture(QStringLiteral("keyframes-turned.mp4"))), QStringLiteral("video")));
        QVERIFY(turn != 0);
        QCOMPARE(rotation(stream(probe(target), QStringLiteral("video"))), turn);
    }

    /// What an iPhone writes in tags of its own, chapters, fonts; what stays out is named (review 7-15).
    void keepsWhatTheFileSays()
    {
        const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
        if (ffmpeg.isEmpty())
            QSKIP("ffmpeg missing");
        const auto make = [&ffmpeg](const QStringList &arguments) {
            return QProcess::execute(ffmpeg, QStringList{QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y")} + arguments) == 0;
        };
        const QString source = fixture(QStringLiteral("keyframes.mp4"));
        const auto tags = [](const QJsonObject &probed) {
            return probed.value(QStringLiteral("format")).toObject().value(QStringLiteral("tags")).toObject();
        };

        const QString phone = m_dir.filePath(QStringLiteral("phone.mov"));
        const QString place = QStringLiteral("+47.4979+019.0402+110.000/"), date = QStringLiteral("2026-07-12T12:30:00+0200");
        QVERIFY(make({QStringLiteral("-i"), source, QStringLiteral("-c"), QStringLiteral("copy"), QStringLiteral("-movflags"), QStringLiteral("use_metadata_tags"),
                      QStringLiteral("-metadata"), QStringLiteral("com.apple.quicktime.location.ISO6709=") + place, QStringLiteral("-metadata"),
                      QStringLiteral("com.apple.quicktime.creationdate=") + date, QStringLiteral("-metadata"), QStringLiteral("com.apple.quicktime.model=iPhone 15"), QStringLiteral("-metadata"),
                      QStringLiteral("creation_time=2026-07-12T10:30:00Z"), phone}));
        QCOMPARE(tags(probe(phone)).value(QStringLiteral("com.apple.quicktime.creationdate")).toString(), date);
        const QString trimmed = m_dir.filePath(QStringLiteral("phone-trimmed.mov"));
        PaneroTrimCut::Clip clip = PaneroTrimCut::cut(phone, 2000, 5000, trimmed, {});
        QVERIFY2(clip.error.isEmpty(), qPrintable(clip.error + clip.detail));
        const QJsonObject kept = tags(probe(trimmed));
        QCOMPARE(kept.value(QStringLiteral("com.apple.quicktime.location.ISO6709")).toString(), place);
        QCOMPARE(kept.value(QStringLiteral("com.apple.quicktime.creationdate")).toString(), date);
        QCOMPARE(kept.value(QStringLiteral("com.apple.quicktime.model")).toString(), QStringLiteral("iPhone 15"));
        QVERIFY(kept.value(QStringLiteral("creation_time")).toString().startsWith(QStringLiteral("2026-07-12T10:30:00")));
        QVERIFY(clip.left.isEmpty());

        // a film with chapters and a font
        QFile chapters(m_dir.filePath(QStringLiteral("chapters.txt")));
        QVERIFY(chapters.open(QIODevice::WriteOnly));
        chapters.write(";FFMETADATA1\n[CHAPTER]\nTIMEBASE=1/1000\nSTART=0\nEND=1500\ntitle=One\n[CHAPTER]\nTIMEBASE=1/1000\nSTART=1500\nEND=4000\ntitle=Two\n"
                       "[CHAPTER]\nTIMEBASE=1/1000\nSTART=4000\nEND=10000\ntitle=Three\n");
        chapters.close();
        QFile font(m_dir.filePath(QStringLiteral("letters.ttf")));
        QVERIFY(font.open(QIODevice::WriteOnly) && font.write(QByteArray(5000, 'f')) == 5000);
        font.close();
        const QString film = m_dir.filePath(QStringLiteral("film.mkv"));
        QVERIFY(make({QStringLiteral("-i"), source, QStringLiteral("-i"), chapters.fileName(), QStringLiteral("-map_metadata"), QStringLiteral("1"),
                      QStringLiteral("-c"), QStringLiteral("copy"), QStringLiteral("-attach"), font.fileName(), QStringLiteral("-metadata:s:t"),
                      QStringLiteral("mimetype=application/x-truetype-font"), film}));
        const QStringList withChapters{QStringLiteral("-show_chapters")};
        QCOMPARE(probe(film, withChapters).value(QStringLiteral("chapters")).toArray().size(), 3);
        const QString part = m_dir.filePath(QStringLiteral("part.mkv"));
        const qint64 key = PaneroTrimCut::keyFramesAround(film, 2100).before;
        clip = PaneroTrimCut::cut(film, key, key + 3000, part, {});
        QVERIFY2(clip.error.isEmpty(), qPrintable(clip.error + clip.detail));
        const QJsonObject cut = probe(part, withChapters);
        const QJsonArray marks = cut.value(QStringLiteral("chapters")).toArray();
        QCOMPARE(marks.size(), 2);
        QCOMPARE(marks.at(0).toObject().value(QStringLiteral("tags")).toObject().value(QStringLiteral("title")).toString(), QStringLiteral("Two"));
        QVERIFY(marks.at(0).toObject().value(QStringLiteral("start_time")).toString().toDouble() < 0.05);
        QVERIFY(qAbs(marks.at(1).toObject().value(QStringLiteral("start_time")).toString().toDouble() - 2.0) < 0.1);
        QVERIFY(qAbs(marks.at(1).toObject().value(QStringLiteral("end_time")).toString().toDouble() - 3.0) < 0.1);
        const QJsonObject attached = stream(cut, QStringLiteral("attachment"));
        QCOMPARE(attached.value(QStringLiteral("extradata_size")).toInt(), 5000);
        QCOMPARE(attached.value(QStringLiteral("tags")).toObject().value(QStringLiteral("filename")).toString(), QStringLiteral("letters.ttf"));
        QVERIFY(clip.left.isEmpty());

        // a cover picture stays out, and is named
        const QString cover = fixture(QStringLiteral("album/cover.jpg"));
        const QString covered = m_dir.filePath(QStringLiteral("covered.mp4"));
        QVERIFY(make({QStringLiteral("-i"), source, QStringLiteral("-i"), cover, QStringLiteral("-map"), QStringLiteral("0"), QStringLiteral("-map"), QStringLiteral("1"),
                      QStringLiteral("-c"), QStringLiteral("copy"), QStringLiteral("-disposition:v:1"), QStringLiteral("attached_pic"), covered}));
        clip = PaneroTrimCut::cut(covered, 1000, 3000, m_dir.filePath(QStringLiteral("uncovered.mp4")), {});
        QVERIFY2(clip.error.isEmpty(), qPrintable(clip.error + clip.detail));
        QCOMPARE(clip.left, QStringList{QStringLiteral("cover")});
    }

    void stopsAndRefuses()
    {
        // stopped by the caller
        const PaneroTrimCut::Clip stopped = PaneroTrimCut::cut(fixture(QStringLiteral("keyframes.mp4")), 0, 9000, m_dir.filePath(QStringLiteral("stop.mp4")), [](int percent) {
            return percent < 20;
        });
        QCOMPARE(stopped.error, QStringLiteral("stopped"));
        // sound only, nothing, a damaged file
        if (QFile::exists(QStringLiteral(PANERO_FIXTURES_DIR "/audio/tone.wav")))
            QCOMPARE(PaneroTrimCut::cut(QStringLiteral(PANERO_FIXTURES_DIR "/audio/tone.wav"), 0, 1000, m_dir.filePath(QStringLiteral("a.wav")), {}).error,
                     QStringLiteral("no-video"));
        QCOMPARE(PaneroTrimCut::cut(m_dir.filePath(QStringLiteral("missing.mp4")), 0, 1000, m_dir.filePath(QStringLiteral("m.mp4")), {}).error,
                 QStringLiteral("open"));
        QFile original(fixture(QStringLiteral("keyframes.mp4")));
        QVERIFY(original.open(QIODevice::ReadOnly));
        QFile damaged(m_dir.filePath(QStringLiteral("damaged.mp4")));
        QVERIFY(damaged.open(QIODevice::WriteOnly));
        damaged.write(original.read(original.size() / 2)); // the index (moov) is at the end
        damaged.close();
        QCOMPARE(PaneroTrimCut::cut(damaged.fileName(), 0, 1000, m_dir.filePath(QStringLiteral("d.mp4")), {}).error, QStringLiteral("open"));
        QCOMPARE(PaneroTrimCut::keyFramesAround(damaged.fileName(), 1000).error, QStringLiteral("open"));
        // review 3-22: a film that is there only in part. What it has can be cut; a clip that
        // would end before the wanted end is no clip.
        const QString streamed = m_dir.filePath(QStringLiteral("streamed.mp4"));
        QCOMPARE(QProcess::execute(QStringLiteral("ffmpeg"), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-i"),
                                                              fixture(QStringLiteral("keyframes.mp4")), QStringLiteral("-c"), QStringLiteral("copy"),
                                                              QStringLiteral("-movflags"), QStringLiteral("+faststart"), streamed}), 0);
        QFile part(streamed);
        QVERIFY(part.resize(part.size() * 6 / 10));
        QCOMPARE(PaneroTrimCut::cut(streamed, 0, 2000, m_dir.filePath(QStringLiteral("p1.mp4")), {}).error, QString());
        QCOMPARE(PaneroTrimCut::cut(streamed, 0, 9000, m_dir.filePath(QStringLiteral("p2.mp4")), {}).error, QStringLiteral("read"));
        // a container that cannot be written
        QCOMPARE(PaneroTrimCut::cut(fixture(QStringLiteral("keyframes.mp4")), 0, 1000, m_dir.filePath(QStringLiteral("x.unknown-format")), {}).error,
                 QStringLiteral("format"));
    }

    /// Panero that crashes during a cut leaves no helper that goes on writing.
    void theHelperEndsWithItsParent()
    {
        const QString helper = QDir::toNativeSeparators(QStringLiteral(PANERO_TRIM_HELPER));
        const QString said = m_dir.filePath(QStringLiteral("said.txt"));
        const QStringList cut = {QStringLiteral("cut"), fixture(QStringLiteral("keyframes.mp4")), QStringLiteral("0"), QStringLiteral("9000"),
                                 m_dir.filePath(QStringLiteral("left.mp4"))};
        QProcessEnvironment slow = QProcessEnvironment::systemEnvironment();
        slow.insert(QStringLiteral("PANERO_TRIM_TEST_DELAY"), QStringLiteral("200"));
        QProcess parent;
        parent.setProcessEnvironment(slow);
        parent.setStandardOutputFile(said);
#ifdef Q_OS_WIN
        parent.setProgram(QStringLiteral("cmd.exe"));
        parent.setNativeArguments(QStringLiteral("/s /c \"\"%1\" \"%2\" & rem\"").arg(helper, cut.join(QStringLiteral("\" \""))));
        parent.start();
#else
        parent.start(QStringLiteral("sh"), QStringList{QStringLiteral("-c"), QStringLiteral("\"$@\"; true"), QStringLiteral("sh"), helper} + cut);
#endif
        QVERIFY(parent.waitForStarted(10000));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(said).size() > 20, 20000); // it is cutting
        parent.kill();
        QVERIFY(parent.waitForFinished(10000));
        QTest::qWait(500);
        const qint64 size = QFileInfo(said).size();
        QTest::qWait(1200); // (six more lines, if it still ran)
        QCOMPARE(QFileInfo(said).size(), size);
        QFile lines(said);
        QVERIFY(lines.open(QIODevice::ReadOnly));
        QVERIFY(!lines.readAll().contains("done"));
    }

    void theHelperAnswersInLines()
    {
        const QString helper = QStringLiteral(PANERO_TRIM_HELPER);
        QVERIFY(QFile::exists(helper));
        QProcess run;
        run.start(helper, {QStringLiteral("key-frames"), fixture(QStringLiteral("keyframes.mp4")), QStringLiteral("6200")});
        QVERIFY(run.waitForFinished(20000));
        QCOMPARE(run.exitCode(), 0);
        QVERIFY(QString::fromUtf8(run.readAllStandardOutput()).startsWith(QStringLiteral("key-frames 6000 7000 100")));

        const QString target = m_dir.filePath(QStringLiteral("helper.mp4"));
        run.start(helper, {QStringLiteral("cut"), fixture(QStringLiteral("keyframes.mp4")), QStringLiteral("1000"), QStringLiteral("4000"), target});
        QVERIFY(run.waitForFinished(20000));
        QCOMPARE(run.exitCode(), 0);
        const QStringList lines = QString::fromUtf8(run.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        QVERIFY(lines.size() > 2);
        QVERIFY(lines.first().startsWith(QStringLiteral("progress ")));
        QVERIFY2(lines.last().startsWith(QStringLiteral("done 1000 ")), qPrintable(lines.last()));
        QCOMPARE(lines.last().section(QLatin1Char(' '), 3, 3), QStringLiteral("2"));

        run.start(helper, {QStringLiteral("inspect"), target});
        QVERIFY(run.waitForFinished(20000));
        const QString inspected = QString::fromUtf8(run.readAllStandardOutput()).trimmed();
        QVERIFY2(inspected.startsWith(QStringLiteral("done 0 ")), qPrintable(inspected));
        QVERIFY(qAbs(inspected.section(QLatin1Char(' '), 2, 2).toLongLong() - 3000) < 150);

        run.start(helper, {QStringLiteral("cut"), m_dir.filePath(QStringLiteral("missing.mp4")), QStringLiteral("0"), QStringLiteral("1000"), target});
        QVERIFY(run.waitForFinished(20000));
        QCOMPARE(run.exitCode(), 1);
        QVERIFY(QString::fromUtf8(run.readAllStandardOutput()).startsWith(QStringLiteral("error open")));
        run.start(helper, {QStringLiteral("cut")});
        QVERIFY(run.waitForFinished(20000));
        QCOMPARE(run.exitCode(), 2);
    }
};

QTEST_GUILESS_MAIN(PaneroTrimCutTest)

#include "panerotrimcuttest.moc"

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "bench.h"
#include "../paneroeditrecipe.h"
#include "../paneroimagedecoder.h"
#include "../paneroimagerotate.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QTimer>

#include <algorithm>
#ifdef __GLIBC__
#include <malloc.h>
#endif

namespace
{
// Peak resident memory of this process (Linux). Writing 5 to clear_refs
// resets the peak to the current size, so each decode is measured alone.
qint64 statusKiB(const QByteArray &key)
{
    QFile status(QStringLiteral("/proc/self/status"));
    if (!status.open(QIODevice::ReadOnly))
        return -1;
    for (const QByteArray &line : status.readAll().split('\n')) {
        if (line.startsWith(key))
            return line.mid(key.size()).trimmed().split(' ').first().toLongLong();
    }
    return -1;
}

void resetPeak()
{
#ifdef __GLIBC__
    // Return freed heap to the system first, or reused memory hides the peak.
    malloc_trim(0);
#endif
    QFile refs(QStringLiteral("/proc/self/clear_refs"));
    if (refs.open(QIODevice::WriteOnly))
        refs.write("5");
}

struct Run {
    double ms = 0;
    qint64 peakMiB = -1;
    PaneroImageFrame::Status status = PaneroImageFrame::Status::Error;
    QSize size;
};

Run decodeOnce(const QString &path, const QSize &bounds)
{
    resetPeak();
    const qint64 before = statusKiB("VmRSS:");
    QElapsedTimer clock;
    clock.start();
    const PaneroImageFrame frame = PaneroImageDecoder::decode(path, bounds);
    Run run;
    run.ms = clock.nsecsElapsed() / 1.0e6;
    const qint64 peak = statusKiB("VmHWM:");
    run.peakMiB = before >= 0 && peak >= 0 ? (peak - before) / 1024 : -1;
    run.status = frame.status;
    run.size = frame.image.size();
    return run;
}

Run medianOf(const QString &path, const QSize &bounds, int runs)
{
    QVector<Run> results;
    for (int i = 0; i < runs; ++i)
        results.append(decodeOnce(path, bounds));
    std::sort(results.begin(), results.end(), [](const Run &a, const Run &b) { return a.ms < b.ms; });
    return results.at(results.size() / 2);
}

QString describe(const Run &run)
{
    switch (run.status) {
    case PaneroImageFrame::Status::Ready:
        return QStringLiteral("%1 ms (%2×%3, +%4 MiB)").arg(run.ms, 0, 'f', 0).arg(run.size.width()).arg(run.size.height()).arg(run.peakMiB);
    case PaneroImageFrame::Status::TooLarge:
        return QStringLiteral("too large");
    default:
        return QStringLiteral("error");
    }
}

QStringList imagesIn(const QString &folder)
{
    QStringList filters;
    for (const QByteArray &format : QImageReader::supportedImageFormats())
        filters << QStringLiteral("*.") + QString::fromLatin1(format);
    const QDir dir(folder);
    QStringList paths;
    for (const QString &name : dir.entryList(filters, QDir::Files, QDir::Name | QDir::IgnoreCase))
        paths << dir.absoluteFilePath(name);
    return paths;
}

struct Browse {
    int photos = 0;
    int decodes = 0;
    double medianMs = 0;
    double maxMs = 0;
    bool complete = true;
};

// Shows the photos one after another as the decoder delivers them, waiting
// @p dwellMs on each, like a user holding or tapping the arrow key.
Browse browse(const QStringList &paths, const QSize &bounds, int dwellMs)
{
    PaneroImageDecoder decoder;
    QString waitingFor;
    bool arrived = false;
    QEventLoop loop;
    // A cached frame arrives inside show(), before the loop runs.
    QObject::connect(&decoder, &PaneroImageDecoder::frameReady, &loop, [&](const QString &path, const PaneroImageFrame &) {
        if (path == waitingFor) {
            arrived = true;
            loop.quit();
        }
    });
    Browse result;
    QVector<double> latencies;
    const int startCount = PaneroImageDecoder::decodeCount();
    for (int i = 0; i < paths.size(); ++i) {
        waitingFor = paths.at(i);
        QElapsedTimer clock;
        clock.start();
        QTimer timeout;
        timeout.setSingleShot(true);
        bool timedOut = false;
        QObject::connect(&timeout, &QTimer::timeout, &loop, [&]() {
            timedOut = true;
            loop.quit();
        });
        timeout.start(30000);
        arrived = false;
        decoder.show(paths.at(i), bounds, paths.value(i + 1), paths.value(i - 1));
        if (!arrived)
            loop.exec();
        if (timedOut) {
            result.complete = false;
            break;
        }
        latencies.append(clock.nsecsElapsed() / 1.0e6);
        if (dwellMs > 0) {
            QEventLoop dwell;
            QTimer::singleShot(dwellMs, &dwell, &QEventLoop::quit);
            dwell.exec();
        }
    }
    // Let the last prefetch finish so it is counted.
    QEventLoop settle;
    QTimer::singleShot(2000, &settle, &QEventLoop::quit);
    settle.exec();
    result.photos = latencies.size();
    result.decodes = PaneroImageDecoder::decodeCount() - startCount;
    if (!latencies.isEmpty()) {
        std::sort(latencies.begin(), latencies.end());
        result.medianMs = latencies.at(latencies.size() / 2);
        result.maxMs = latencies.last();
    }
    return result;
}
}

int runDecoderBench(const QString &folder)
{
    QTextStream out(stdout);
    out.setCodec("UTF-8");
    const QStringList photos = imagesIn(folder);
    const QStringList series = imagesIn(QDir(folder).filePath(QStringLiteral("browse")));
    if (photos.isEmpty()) {
        out << "No images in " << folder << " (create them with --generate-large).\n";
        return 1;
    }
    const QSize screen(1920, 1080);
    const QSize wide(3840, 1600);
    out << QStringLiteral("| Photo | Pixels | Preview 1920×1080 | Preview 3840×1600 | Full resolution |\n");
    out << "|---|---|---|---|---|\n";
    for (const QString &path : photos) {
        QImageReader reader(path);
        const QSize size = reader.size();
        // Warm the page cache so file reading does not dominate.
        decodeOnce(path, QSize(64, 64));
        out << "| " << QFileInfo(path).fileName() << " | " << QString::number(qint64(size.width()) * size.height() / 1.0e6, 'f', 1)
            << " MP | " << describe(medianOf(path, screen, 3)) << " | " << describe(medianOf(path, wide, 3)) << " | "
            << describe(decodeOnce(path, QSize())) << " |\n";
        out.flush();
    }
    if (series.size() > 1) {
        out << QStringLiteral("\n| Browsing %1 photos at 3840×1600 | Decodes | Decodes per photo | Median wait | Longest wait |\n").arg(series.size());
        out << "|---|---|---|---|---|\n";
        for (int dwell : {0, 150, 400}) {
            const Browse run = browse(series, wide, dwell);
            out << "| next photo " << (dwell == 0 ? QStringLiteral("as soon as shown") : QStringLiteral("after %1 ms").arg(dwell))
                << (run.complete ? QString() : QStringLiteral(" (timed out)")) << " | " << run.decodes << " | "
                << QString::number(double(run.decodes) / qMax(1, run.photos), 'f', 2) << " | "
                << QString::number(run.medianMs, 'f', 0) << " ms | " << QString::number(run.maxMs, 'f', 0) << " ms |\n";
            out.flush();
        }
    }
    // Direct rotation in View mode (V3): a copy of each photo is turned right
    // and back, with the whole safe write sequence (fsync, read-back, rename).
    QTemporaryDir work(QDir(folder).filePath(QStringLiteral("rotate-XXXXXX")));
    out << "\n| Photo | Rotate right (saved) | Rotate back | Method |\n|---|---|---|---|\n";
    for (const QString &path : photos) {
        if (QImageReader::imageFormat(path) != "jpeg")
            continue;
        const QString copy = work.filePath(QFileInfo(path).fileName());
        QFile::remove(copy);
        QFile::copy(path, copy);
        QElapsedTimer timer;
        timer.start();
        const auto right = PaneroImageRotate::rotate(PaneroImageSave::inspect(copy, false), 1);
        const qint64 rightMs = timer.restart();
        const auto back = PaneroImageRotate::rotate(right.after, -1);
        const qint64 backMs = timer.elapsed();
        const QString method = !right.error.isEmpty() ? right.error
            : right.applied == PaneroImageRotate::Applied::Pixels ? QStringLiteral("lossless pixels")
            : right.applied == PaneroImageRotate::Applied::OrientationTag ? QStringLiteral("Orientation tag") : QStringLiteral("re-encoded");
        out << "| " << QFileInfo(path).fileName() << " | " << rightMs << " ms | " << (back.error.isEmpty() ? QString::number(backMs) + QStringLiteral(" ms") : back.error)
            << " | " << method << " |\n";
        out.flush();
    }

    // The editor (V4): a typical edit with a 2.5° straighten. The preview
    // renders its geometry once and then only the tone while a slider moves.
    PaneroEditRecipe recipe;
    recipe.tone.exposure = 30;
    recipe.tone.contrast = 15;
    recipe.tone.shadows = 20;
    recipe.tone.temperature = 10;
    recipe.tone.vibrance = 15;
    recipe.straighten = 25;
    recipe.crop = QRectF(0.05, 0.05, 0.9, 0.9);
    out << "\n| Photo | Export (full size) | Preview geometry 3840×1600 | Preview tone step | Threads |\n|---|---|---|---|---|\n";
    for (const QString &path : photos) {
        const PaneroImageFrame frame = PaneroImageDecoder::decode(path, QSize(), false);
        if (frame.status != PaneroImageFrame::Status::Ready)
            continue;
        QElapsedTimer timer;
        timer.start();
        // What a save does: whole up to 64 MP, in bands above (D-042).
        const QImage exported = PaneroImageOps::render(frame.image, recipe);
        const qint64 exportMs = timer.restart();
        const QImage base = frame.image.scaled(wide * 1.15, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        const QImage geometry = PaneroImageOps::geometry(base, recipe, false, wide);
        const qint64 geometryMs = timer.restart();
        QVector<qint64> steps;
        for (int step = 0; step < 5; ++step) {
            QImage toned = geometry;
            recipe.tone.exposure += 5;
            timer.restart();
            PaneroImageOps::applyTone(toned, recipe.tone);
            steps.append(timer.elapsed());
        }
        std::sort(steps.begin(), steps.end());
        out << "| " << QFileInfo(path).fileName() << " | "
            << (exported.isNull() ? QStringLiteral("over the editing limit") : QStringLiteral("%1 ms").arg(exportMs)) << " | " << geometryMs
            << " ms | " << steps.at(steps.size() / 2) << " ms | " << QThread::idealThreadCount() << " |\n";
        out.flush();
    }
    return 0;
}

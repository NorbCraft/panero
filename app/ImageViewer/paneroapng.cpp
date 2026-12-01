/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroapng.h"
#include "paneroimagedecoder.h"

#include <QColorSpace>
#include <QFile>
#include <QPainter>
#include <QtEndian>
#include <climits>
#include <zlib.h>

namespace
{
const QByteArray pngSignature = QByteArray::fromHex("89504e470d0a1a0a");
constexpr qint64 MaxAnimationBytes = 32LL * 1024 * 1024;
constexpr int MaxFrames = 256;

quint32 u32(const char *data)
{
    return qFromBigEndian<quint32>(data);
}

void appendChunk(QByteArray &output, const QByteArray &type, const QByteArray &data)
{
    char length[4];
    qToBigEndian(quint32(data.size()), length);
    output.append(length, 4);
    const int start = output.size();
    output.append(type);
    output.append(data);
    const auto *body = reinterpret_cast<const Bytef *>(output.constData() + start);
    const auto crc = crc32(0, body, uInt(output.size() - start));
    char checksum[4];
    qToBigEndian(quint32(crc), checksum);
    output.append(checksum, 4);
}

bool hasAnimation(QFile &file)
{
    if (file.read(8) != pngSignature)
        return false;
    for (int i = 0; i < 128; ++i) {
        const QByteArray header = file.read(8);
        if (header.size() != 8)
            return false;
        const QByteArray type = header.mid(4, 4);
        if (type == QByteArrayLiteral("acTL"))
            return u32(header.constData()) == 8;
        if (type == QByteArrayLiteral("IDAT") || type == QByteArrayLiteral("IEND"))
            return false;
        if (!file.seek(file.pos() + qint64(u32(header.constData())) + 4))
            return false;
    }
    return false;
}

struct Frame {
    QRect area;
    int delay = 100;
    uchar dispose = 0;
    uchar blend = 0;
    QByteArray compressed;
};

bool renderFrame(const QByteArray &header, const QByteArray &prefix, const Frame &frame,
                 const QSize &original, QImage &canvas, QVector<QPair<QImage, int>> &frames)
{
    if (frame.compressed.isEmpty())
        return false;
    QByteArray ihdr = header;
    qToBigEndian(quint32(frame.area.width()), ihdr.data());
    qToBigEndian(quint32(frame.area.height()), ihdr.data() + 4);
    QByteArray png = pngSignature;
    appendChunk(png, QByteArrayLiteral("IHDR"), ihdr);
    png.append(prefix);
    appendChunk(png, QByteArrayLiteral("IDAT"), frame.compressed);
    appendChunk(png, QByteArrayLiteral("IEND"), {});
    QImage decoded = QImage::fromData(png, "PNG");
    if (decoded.isNull())
        return false;
    if (decoded.colorSpace().isValid())
        decoded.convertToColorSpace(QColorSpace::SRgb);
    const double x = double(canvas.width()) / original.width();
    const double y = double(canvas.height()) / original.height();
    const QRectF target(frame.area.x() * x, frame.area.y() * y, frame.area.width() * x, frame.area.height() * y);
    const QImage previous = frame.dispose == 2 ? canvas : QImage();
    {
        QPainter painter(&canvas);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.setCompositionMode(frame.blend ? QPainter::CompositionMode_SourceOver : QPainter::CompositionMode_Source);
        painter.drawImage(target, decoded);
    }
    frames.append({canvas, frame.delay});
    if (frame.dispose == 2) {
        canvas = previous;
    } else if (frame.dispose == 1) {
        QPainter painter(&canvas);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(target, Qt::transparent);
    }
    return true;
}
}

void loadPaneroApng(const QString &path, const QSize &bounds, PaneroImageFrame &result)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || !hasAnimation(file))
        return;
    result.canEdit = false;
    if (file.size() > MaxAnimationBytes || !file.seek(8))
        return;
    const QByteArray chunks = file.read(MaxAnimationBytes);
    QByteArray ihdr;
    QByteArray prefix;
    QSize original;
    QImage canvas;
    Frame frame;
    QVector<QPair<QImage, int>> frames;
    bool seenIdat = false;
    bool seenEnd = false;
    quint32 expected = 0;
    quint32 declared = 0;
    int loops = 0;
    for (int pos = 0; chunks.size() - pos >= 12;) {
        const char *chunk = chunks.constData() + pos;
        const quint32 length = u32(chunk);
        if (length > quint32(chunks.size() - pos - 12))
            return;
        const QByteArray type(chunk + 4, 4);
        const QByteArray body = QByteArray::fromRawData(chunk + 8, int(length));
        if (crc32(0, reinterpret_cast<const Bytef *>(chunk + 4), length + 4) != u32(chunk + 8 + length))
            return;
        if (type == QByteArrayLiteral("IHDR") && length == 13 && ihdr.isEmpty()) {
            const quint32 width = u32(body.constData());
            const quint32 height = u32(body.constData() + 4);
            if (!width || !height || quint64(width) * height > 16ULL * 1024 * 1024)
                return;
            original = QSize(int(width), int(height));
            ihdr = QByteArray(body.constData(), body.size());
        } else if (type == QByteArrayLiteral("acTL") && length == 8 && !declared && !seenIdat && original.isValid()) {
            declared = u32(body.constData());
            const quint32 plays = u32(body.constData() + 4);
            loops = plays ? int(qMin(plays - 1, quint32(INT_MAX))) : -1;
            QSize target = original;
            const QSize limit = bounds.boundedTo(QSize(640, 480));
            if (target.width() > limit.width() || target.height() > limit.height())
                target.scale(limit, Qt::KeepAspectRatio);
            target = target.expandedTo(QSize(1, 1));
            if (declared < 2 || declared > MaxFrames || quint64(declared) * target.width() * target.height() * 4 > MaxAnimationBytes)
                return;
            canvas = QImage(target, QImage::Format_ARGB32_Premultiplied);
            canvas.fill(Qt::transparent);
        } else if (type == QByteArrayLiteral("fcTL")) {
            if (!declared || length != 26 || u32(body.constData()) != expected++ || frames.size() >= int(declared))
                return;
            if (frame.area.isValid() && !renderFrame(ihdr, prefix, frame, original, canvas, frames))
                return;
            const quint32 width = u32(body.constData() + 4);
            const quint32 height = u32(body.constData() + 8);
            const quint32 x = u32(body.constData() + 12);
            const quint32 y = u32(body.constData() + 16);
            if (!width || !height || quint64(x) + width > quint32(original.width()) || quint64(y) + height > quint32(original.height()))
                return;
            const int numerator = qFromBigEndian<quint16>(body.constData() + 20);
            const int denominator = qFromBigEndian<quint16>(body.constData() + 22);
            frame = Frame();
            frame.area = QRect(int(x), int(y), int(width), int(height));
            frame.delay = qMax(20, numerator * 1000 / (denominator ? denominator : 100));
            frame.dispose = uchar(body.at(24));
            frame.blend = uchar(body.at(25));
            if (!seenIdat && frame.area != QRect(QPoint(), original))
                return;
            if (frame.dispose > 2 || frame.blend > 1)
                return;
        } else if (type == QByteArrayLiteral("IDAT")) {
            seenIdat = true;
            if (frame.area.isValid() && frames.isEmpty())
                frame.compressed.append(body);
        } else if (type == QByteArrayLiteral("fdAT")) {
            if (!seenIdat || !frame.area.isValid() || length < 4 || u32(body.constData()) != expected++)
                return;
            frame.compressed.append(body.constData() + 4, body.size() - 4);
        } else if (type == QByteArrayLiteral("IEND")) {
            seenEnd = true;
            break;
        } else if (!seenIdat && !ihdr.isEmpty()) {
            // The PNG decoder applies palette, transparency and colour chunks to every frame.
            if (type == QByteArrayLiteral("PLTE") || type == QByteArrayLiteral("tRNS") || type == QByteArrayLiteral("gAMA")
                || type == QByteArrayLiteral("cHRM") || type == QByteArrayLiteral("sRGB") || type == QByteArrayLiteral("iCCP"))
                prefix.append(chunk, int(length) + 12);
        }
        pos += int(length) + 12;
    }
    if (seenEnd && frame.area.isValid() && frames.size() + 1 == int(declared)
        && renderFrame(ihdr, prefix, frame, original, canvas, frames)) {
        result.animation = frames;
        result.loops = loops;
    }
}

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroeditrecipe.h"

#include <QColorSpace>
#include <QtMath>

#include <cmath>

bool PaneroTone::operator==(const PaneroTone &other) const
{
    return exposure == other.exposure && contrast == other.contrast && saturation == other.saturation &&
           warmth == other.warmth && tint == other.tint && black == other.black &&
           midtone == other.midtone && white == other.white;
}

bool PaneroEditRecipe::operator==(const PaneroEditRecipe &other) const
{
    return tone == other.tone && crop == other.crop && turns == other.turns &&
           flipHorizontal == other.flipHorizontal && flipVertical == other.flipVertical &&
           straighten == other.straighten && fixedPixels == other.fixedPixels && dpi == other.dpi;
}

namespace
{
constexpr int maxSide = 32768;
constexpr qint64 maxPixels = 32LL * 1024 * 1024;

struct Rotation {
    QSize size;
    double cosine;
    double sine;
};

Rotation rotation(const QSize &source, const PaneroEditRecipe &recipe)
{
    const QSize oriented = recipe.turns % 2 ? source.transposed() : source;
    const double radians = qDegreesToRadians(recipe.straighten / 10.0);
    const double cosine = std::cos(radians);
    const double sine = std::sin(radians);
    const double aspect = double(oriented.width()) / oriented.height();
    const double scale = 1.0 / (cosine + std::abs(sine) * qMax(aspect, 1 / aspect));
    const QSize safe(qMax(1, int(oriented.width() * scale)), qMax(1, int(oriented.height() * scale)));
    return {safe, cosine, sine};
}

struct Sample {
    double r = 0;
    double g = 0;
    double b = 0;
    double a = 0;

    void add(QRgba64 pixel, double weight)
    {
        const double alpha = pixel.alpha() / 65535.0;
        r += pixel.red() * alpha * weight;
        g += pixel.green() * alpha * weight;
        b += pixel.blue() * alpha * weight;
        a += alpha * weight;
    }

    QRgba64 pixel(double total = 1.0) const
    {
        if (a <= 0 || total <= 0)
            return QRgba64::fromRgba64(0, 0, 0, 0);
        auto channel = [](double value) { return quint16(qRound(qBound(0.0, value, 65535.0))); };
        return QRgba64::fromRgba64(channel(r / a), channel(g / a), channel(b / a), channel(a / total * 65535));
    }
};

const QRgba64 *line(const QImage &image, int y)
{
    return reinterpret_cast<const QRgba64 *>(image.constScanLine(y));
}

QRgba64 *line(QImage &image, int y)
{
    return reinterpret_cast<QRgba64 *>(image.scanLine(y));
}

double cubic(double x)
{
    x = std::abs(x);
    if (x < 1)
        return ((1.5 * x - 2.5) * x) * x + 1;
    if (x < 2)
        return ((-0.5 * x + 2.5) * x - 4) * x + 2;
    return 0;
}

QRgba64 bicubic(const QImage &image, double x, double y)
{
    const int left = int(std::floor(x));
    const int top = int(std::floor(y));
    Sample sum;
    for (int dy = -1; dy <= 2; ++dy) {
        const auto *pixels = line(image, qBound(0, top + dy, image.height() - 1));
        const double vertical = cubic(y - top - dy);
        for (int dx = -1; dx <= 2; ++dx)
            sum.add(pixels[qBound(0, left + dx, image.width() - 1)], vertical * cubic(x - left - dx));
    }
    return sum.pixel();
}

QImage orient(const QImage &source, const PaneroEditRecipe &recipe, const Rotation &geometry, const QRect &crop)
{
    QImage output(crop.size(), QImage::Format_RGBA64);
    if (output.isNull())
        return {};
    output.setColorSpace(source.colorSpace());
    const QSize oriented = recipe.turns % 2 ? source.size().transposed() : source.size();
    const QPointF outputCenter((geometry.size.width() - 1) / 2.0, (geometry.size.height() - 1) / 2.0);
    const QPointF sourceCenter((oriented.width() - 1) / 2.0, (oriented.height() - 1) / 2.0);
    for (int y = 0; y < output.height(); ++y) {
        auto *target = line(output, y);
        for (int x = 0; x < output.width(); ++x) {
            const QPointF relative = QPointF(crop.x() + x, crop.y() + y) - outputCenter;
            QPointF point(relative.x() * geometry.cosine + relative.y() * geometry.sine,
                          relative.y() * geometry.cosine - relative.x() * geometry.sine);
            point += sourceCenter;
            if (recipe.flipHorizontal)
                point.setX(oriented.width() - 1 - point.x());
            if (recipe.flipVertical)
                point.setY(oriented.height() - 1 - point.y());
            switch (recipe.turns) {
            case 1: point = QPointF(point.y(), source.height() - 1 - point.x()); break;
            case 2: point = QPointF(source.width() - 1 - point.x(), source.height() - 1 - point.y()); break;
            case 3: point = QPointF(source.width() - 1 - point.y(), point.x()); break;
            default: break;
            }
            target[x] = recipe.straighten ? bicubic(source, point.x(), point.y())
                                         : line(source, qRound(point.y()))[qRound(point.x())];
        }
    }
    return output;
}

void applyTone(QImage &image, const PaneroTone &tone)
{
    if (tone == PaneroTone())
        return;

    const double exposure = std::exp2(tone.exposure / 10.0);
    const double contrast = std::exp2(tone.contrast / 100.0);
    const double saturation = 1 + tone.saturation / 100.0;
    const double gamma = std::log(0.5) / std::log(qBound(0.02, double(tone.midtone - tone.black) / (tone.white - tone.black), 0.98));
    const double warmth = tone.warmth / 280.0;
    const double tint = tone.tint / 360.0;
    QVector<double> levels(65536);
    for (int i = 0; i < levels.size(); ++i) {
        const double value = (i / 65535.0 * exposure - 0.5) * contrast + 0.5;
        levels[i] = std::pow(qBound(0.0, (value * 100 - tone.black) / (tone.white - tone.black), 1.0), gamma);
    }
    auto channel = [](double value) { return quint16(qRound(qBound(0.0, value, 1.0) * 65535)); };
    for (int y = 0; y < image.height(); ++y) {
        auto *pixels = line(image, y);
        for (int x = 0; x < image.width(); ++x) {
            const auto pixel = pixels[x];
            const double r = levels.at(pixel.red()) * (1 + warmth + tint);
            const double g = levels.at(pixel.green()) * (1 - tint);
            const double b = levels.at(pixel.blue()) * (1 - warmth + tint);
            const double luminance = 0.2126 * r + 0.7152 * g + 0.0722 * b;
            pixels[x] = QRgba64::fromRgba64(channel(luminance + (r - luminance) * saturation),
                                            channel(luminance + (g - luminance) * saturation),
                                            channel(luminance + (b - luminance) * saturation), pixel.alpha());
        }
    }
}

double lanczos(double position)
{
    if (std::abs(position) >= 3)
        return 0;
    if (std::abs(position) < 1e-8)
        return 1;
    const double angle = 3.141592653589793 * position;
    return std::sin(angle) * std::sin(angle / 3) * 3 / (angle * angle);
}

QImage resampleAxis(const QImage &source, int side, bool horizontal)
{
    const int oldSide = horizontal ? source.width() : source.height();
    if (oldSide == side)
        return source;

    const QSize outputSize = horizontal ? QSize(side, source.height()) : QSize(source.width(), side);
    if (!PaneroImageOps::validSize(outputSize))
        return {};
    QImage output(outputSize, QImage::Format_RGBA64);
    if (output.isNull())
        return {};
    output.setColorSpace(source.colorSpace());
    const double scale = double(side) / oldSide;
    const double filterScale = qMin(1.0, scale);
    for (int position = 0; position < side; ++position) {
        const double center = (position + 0.5) / scale - 0.5;
        const int first = int(std::ceil(center - 3 / filterScale));
        const int last = int(std::floor(center + 3 / filterScale));
        QVector<double> weights(last - first + 1);
        double total = 0;
        for (int sample = first; sample <= last; ++sample) {
            const double weight = lanczos((sample - center) * filterScale);
            total += weight;
            weights[sample - first] = weight;
        }
        const int lines = horizontal ? output.height() : output.width();
        for (int other = 0; other < lines; ++other) {
            Sample sum;
            for (int sample = first; sample <= last; ++sample) {
                const int index = qBound(0, sample, oldSide - 1);
                const auto pixel = horizontal ? line(source, other)[index] : line(source, index)[other];
                sum.add(pixel, weights.at(sample - first));
            }
            if (horizontal)
                line(output, other)[position] = sum.pixel(total);
            else
                line(output, position)[other] = sum.pixel(total);
        }
    }
    return output;
}

QImage resize(const QImage &source, const QSize &target)
{
    if (!PaneroImageOps::validSize(target))
        return {};
    // Shrink the intermediate dimension first to keep its allocation bounded.
    if (qint64(target.width()) * source.height() <= qint64(target.height()) * source.width())
        return resampleAxis(resampleAxis(source, target.width(), true), target.height(), false);
    return resampleAxis(resampleAxis(source, target.height(), false), target.width(), true);
}
}

QSize PaneroImageOps::geometrySize(const QSize &source, const PaneroEditRecipe &recipe)
{
    return source.isEmpty() ? QSize() : rotation(source, recipe).size;
}

QRect PaneroImageOps::cropPixels(const QSize &geometry, const QRectF &crop)
{
    const int left = qBound(0, qRound(crop.left() * geometry.width()), geometry.width() - 1);
    const int top = qBound(0, qRound(crop.top() * geometry.height()), geometry.height() - 1);
    const int right = qBound(left + 1, qRound(crop.right() * geometry.width()), geometry.width());
    const int bottom = qBound(top + 1, qRound(crop.bottom() * geometry.height()), geometry.height());
    return QRect(left, top, right - left, bottom - top);
}

QRectF PaneroImageOps::fitRatio(const QRectF &crop, const QSize &geometry, double ratio)
{
    if (ratio <= 0 || geometry.isEmpty())
        return crop;
    const double relative = ratio * geometry.height() / geometry.width();
    const double width = qMin(crop.width(), crop.height() * relative);
    const double height = width / relative;
    return QRectF(crop.center() - QPointF(width / 2, height / 2), QSizeF(width, height));
}

PaneroEditRecipe PaneroImageOps::adapt(const PaneroEditRecipe &recipe, const QSize &oldSize, const QSize &newSize)
{
    auto result = recipe;
    if (recipe.crop == QRectF(0, 0, 1, 1) ||
        qint64(oldSize.width()) * newSize.height() == qint64(newSize.width()) * oldSize.height())
        return result;
    const auto oldGeometry = geometrySize(oldSize, recipe);
    const auto newGeometry = geometrySize(newSize, recipe);
    const double ratio = recipe.crop.width() * oldGeometry.width() / (recipe.crop.height() * oldGeometry.height());
    result.crop = fitRatio(QRectF(0, 0, 1, 1), newGeometry, ratio);
    return result;
}

bool PaneroImageOps::validSize(const QSize &size)
{
    return !size.isEmpty() && size.width() <= maxSide && size.height() <= maxSide
           && qint64(size.width()) * size.height() <= maxPixels;
}

QImage PaneroImageOps::apply(const QImage &image, const PaneroEditRecipe &recipe, bool showCropCanvas, const QSize &limit)
{
    if (image.isNull())
        return {};
    const auto geometry = rotation(image.size(), recipe);
    const QRect crop = showCropCanvas ? QRect(QPoint(), geometry.size) : cropPixels(geometry.size, recipe.crop);
    auto source = image.convertToFormat(QImage::Format_RGBA64);
    if (source.isNull())
        return {};
    auto output = orient(source, recipe, geometry, crop);
    source = QImage();
    if (output.isNull())
        return {};
    applyTone(output, recipe.tone);
    QSize desired = output.size();
    if (!showCropCanvas && !recipe.fixedPixels.isEmpty())
        desired = recipe.fixedPixels;
    if (!limit.isEmpty() && (desired.width() > limit.width() || desired.height() > limit.height()))
        desired.scale(limit, Qt::KeepAspectRatio);
    output = resize(output, desired);
    if (!output.isNull() && recipe.dpi > 0) {
        output.setDotsPerMeterX(qRound(recipe.dpi / 0.0254));
        output.setDotsPerMeterY(output.dotsPerMeterX());
    }
    return output;
}

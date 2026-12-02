/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroeditrecipe.h"

#include <QColorSpace>
#include <QtConcurrentMap>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <numeric>

bool PaneroTone::operator==(const PaneroTone &other) const
{
    return exposure == other.exposure && contrast == other.contrast && highlights == other.highlights
        && shadows == other.shadows && whites == other.whites && blacks == other.blacks
        && temperature == other.temperature && tint == other.tint && vibrance == other.vibrance
        && saturation == other.saturation;
}

bool PaneroEditRecipe::operator==(const PaneroEditRecipe &other) const
{
    return tone == other.tone && sameGeometry(other);
}

bool PaneroEditRecipe::sameGeometry(const PaneroEditRecipe &other) const
{
    return crop == other.crop && turns == other.turns && flipHorizontal == other.flipHorizontal
        && flipVertical == other.flipVertical && straighten == other.straighten
        && resizeWidth == other.resizeWidth && dpi == other.dpi;
}

namespace
{
constexpr int maxSide = 32768;
// About 1.5 GB at the peak of a save (V4: 61 MP cameras fit; larger photos
// need a tiled export).
constexpr qint64 maxPixels = 64LL * 1024 * 1024;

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
    // Rows in parallel; output rows are addressed directly (scanLine() of
    // a shared QImage is not thread-safe), the source is only read.
    uchar *bits = output.bits();
    const qsizetype stride = output.bytesPerLine();
    QVector<int> rows(output.height());
    std::iota(rows.begin(), rows.end(), 0);
    QtConcurrent::blockingMap(rows, [&](int y) {
        auto *target = reinterpret_cast<QRgba64 *>(bits + y * stride);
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
    });
    return output;
}

double srgbToLinear(double value)
{
    return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

double linearToSrgb(double value)
{
    return value <= 0.0031308 ? value * 12.92 : 1.055 * std::pow(value, 1 / 2.4) - 0.055;
}

/// 16-bit sRGB code values to linear light and back (the photo's own
/// values are treated as sRGB-encoded, as Qt decodes them).
struct LinearTables {
    QVector<float> toLinear;
    QVector<quint16> toEncoded;
    LinearTables()
        : toLinear(65536)
        , toEncoded(65536)
    {
        for (int i = 0; i < 65536; ++i) {
            toLinear[i] = float(srgbToLinear(i / 65535.0));
            toEncoded[i] = quint16(qRound(linearToSrgb(i / 65535.0) * 65535));
        }
    }
};

const LinearTables &linearTables()
{
    static const LinearTables tables;
    return tables;
}

inline int code(float linear)
{
    return linear <= 0 ? 0 : linear >= 1 ? 65535 : int(linear * 65535 + 0.5f);
}

/// Bumps that peak at 1 for x = 1/4 (shadows) or 3/4 (highlights) and
/// leave the other end almost untouched.
double shadowBump(double x)
{
    return x <= 0 || x >= 1 ? 0 : x * (1 - x) * (1 - x) * (1 - x) * 256 / 27;
}

double highlightBump(double x)
{
    return x <= 0 || x >= 1 ? 0 : x * x * x * (1 - x) * 256 / 27;
}

/// The light curve on a perceptual value (linear^(1/2.2)); exposure is
/// applied before it (@p x includes it). Each control is monotonic over
/// its whole range.
double lightCurve(double x, const PaneroTone &tone)
{
    // Exposure brightens with a soft shoulder that reaches white exactly
    // where the photo's white lands, instead of a hard clip.
    const double top = std::pow(std::exp2(tone.exposure / 100.0), 1 / 2.2);
    constexpr double knee = 0.8;
    if (top > 1 && x > knee) {
        const double reach = (top - knee) / (1 - knee);
        const double bend = (reach - 1) / reach;
        const double u = qMin(x, top) - knee;
        x = knee + u / (1 + bend * u / (1 - knee));
    }
    // Blacks and Whites move the end points.
    const double black = -tone.blacks / 100.0 * 0.1;
    const double white = 1 - tone.whites / 100.0 * 0.2;
    x = (x - black) / (white - black);
    // Shadows and Highlights lift or lower their part of the range.
    // The amplitudes keep the curve rising: the bumps' steepest slopes are
    // 256/27 at their outer end and 64/27 inside.
    const double shadows = tone.shadows / 100.0 * (tone.shadows > 0 ? 0.3 : 0.1);
    const double highlights = tone.highlights / 100.0 * (tone.highlights > 0 ? 0.1 : 0.3);
    x += shadows * shadowBump(x) + highlights * highlightBump(x);
    // Contrast: an S-curve around the middle grey of the perceptual range.
    if (tone.contrast && x > 0 && x < 1) {
        const double s = x * x * (3 - 2 * x);
        x += tone.contrast / 100.0 * (s - x);
    }
    return qBound(0.0, x, 1.0);
}
}

void PaneroImageOps::applyTone(QImage &image, const PaneroTone &tone)
{
    if (tone == PaneroTone() || image.isNull())
        return;
    if (image.format() != QImage::Format_RGBA64)
        image = image.convertToFormat(QImage::Format_RGBA64);
    const LinearTables &tables = linearTables();

    // White balance as gains in linear light, normalised so that white
    // keeps its brightness; exposure is part of the light curve.
    const double warm = tone.temperature / 100.0 * 0.35;
    const double magenta = tone.tint / 100.0 * 0.25;
    double red = std::exp(warm + magenta / 2);
    double green = std::exp(-magenta);
    double blue = std::exp(-warm + magenta / 2);
    const double norm = 0.2126 * red + 0.7152 * green + 0.0722 * blue;
    const float gains[3] = {float(red / norm), float(green / norm), float(blue / norm)};

    // Luminance (as a 16-bit sRGB code) → the factor that applies exposure
    // and the light curve to all three channels alike, keeping the hue.
    QVector<float> factor(65536);
    const double exposure = std::exp2(tone.exposure / 100.0);
    const bool curve = tone.exposure || tone.contrast || tone.highlights || tone.shadows || tone.whites || tone.blacks;
    for (int i = 0; i < 65536; ++i) {
        if (!curve) {
            factor[i] = 1;
            continue;
        }
        const double luminance = tables.toLinear.at(i);
        const double x = std::pow(qMax(luminance, 1e-9) * exposure, 1 / 2.2);
        const double result = std::pow(lightCurve(x, tone), 2.2);
        factor[i] = luminance > 1e-9 ? float(result / luminance) : float(exposure);
    }
    const float saturation = 1 + tone.saturation / 100.0f;
    const float vibrance = tone.vibrance / 100.0f;
    const bool colour = tone.saturation || tone.vibrance;

    // Rows in parallel; the pixel pointer is taken once (QImage::scanLine
    // is not thread-safe).
    uchar *bits = image.bits();
    const qsizetype stride = image.bytesPerLine();
    const int width = image.width();
    QVector<int> rows(image.height());
    std::iota(rows.begin(), rows.end(), 0);
    QtConcurrent::blockingMap(rows, [&](int y) {
        auto *pixels = reinterpret_cast<QRgba64 *>(bits + y * stride);
        for (int x = 0; x < width; ++x) {
            const QRgba64 pixel = pixels[x];
            float r = tables.toLinear.at(pixel.red()) * gains[0];
            float g = tables.toLinear.at(pixel.green()) * gains[1];
            float b = tables.toLinear.at(pixel.blue()) * gains[2];
            const float luminance = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            const float scale = factor.at(tables.toEncoded.at(code(luminance)));
            r *= scale;
            g *= scale;
            b *= scale;
            const float light = luminance * scale;
            float chroma = 1;
            if (colour) {
                const float high = std::max({r, g, b});
                const float low = std::min({r, g, b});
                const float purity = high > 1e-6f ? (high - low) / high : 0;
                // Vibrance favours the muted colours (and skin stays natural).
                chroma = saturation * (1 + vibrance * (vibrance > 0 ? 1 - purity : purity));
            }
            // Colours beyond white or below black move towards grey
            // instead of shifting hue.
            const float high = std::max({r, g, b});
            const float low = std::min({r, g, b});
            if (high > light)
                chroma = qMin(chroma, qMax(0.0f, (1 - light) / (high - light)));
            if (low < light)
                chroma = qMin(chroma, qMax(0.0f, light / (light - low)));
            r = light + (r - light) * chroma;
            g = light + (g - light) * chroma;
            b = light + (b - light) * chroma;
            pixels[x] = QRgba64::fromRgba64(tables.toEncoded.at(code(r)), tables.toEncoded.at(code(g)), tables.toEncoded.at(code(b)),
                                            pixel.alpha());
        }
    });
}

namespace
{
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
    uchar *bits = output.bits();
    const qsizetype stride = output.bytesPerLine();
    auto target = [bits, stride](int y) { return reinterpret_cast<QRgba64 *>(bits + y * stride); };
    // Output columns (or rows) in parallel; each writes only its own pixels.
    QVector<int> positions(side);
    std::iota(positions.begin(), positions.end(), 0);
    QtConcurrent::blockingMap(positions, [&](int position) {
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
                target(other)[position] = sum.pixel(total);
            else
                target(position)[other] = sum.pixel(total);
        }
    });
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

QSize PaneroImageOps::outputSize(const QSize &source, const PaneroEditRecipe &recipe)
{
    if (source.isEmpty())
        return {};
    const QSize crop = cropPixels(geometrySize(source, recipe), recipe.crop).size();
    if (recipe.resizeWidth <= 0 || recipe.resizeWidth == crop.width())
        return crop;
    return QSize(recipe.resizeWidth, qMax(1, qRound(double(recipe.resizeWidth) * crop.height() / crop.width())));
}

QImage PaneroImageOps::geometry(const QImage &image, const PaneroEditRecipe &recipe, bool showCropCanvas, const QSize &limit)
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
    QSize desired = output.size();
    if (!showCropCanvas && recipe.resizeWidth > 0)
        desired = QSize(recipe.resizeWidth, qMax(1, qRound(double(recipe.resizeWidth) * output.height() / output.width())));
    if (!limit.isEmpty() && (desired.width() > limit.width() || desired.height() > limit.height()))
        desired.scale(limit, Qt::KeepAspectRatio);
    output = resize(output, desired);
    if (!output.isNull() && recipe.dpi > 0) {
        output.setDotsPerMeterX(qRound(recipe.dpi / 0.0254));
        output.setDotsPerMeterY(output.dotsPerMeterX());
    }
    return output;
}

QImage PaneroImageOps::apply(const QImage &image, const PaneroEditRecipe &recipe, bool showCropCanvas, const QSize &limit)
{
    QImage output = geometry(image, recipe, showCropCanvas, limit);
    applyTone(output, recipe.tone);
    return output;
}

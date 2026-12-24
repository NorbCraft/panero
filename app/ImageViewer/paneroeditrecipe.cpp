/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroeditrecipe.h"

#include <QColorSpace>
#include <QPainter>
#include <QtConcurrentMap>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <cstring>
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
    return tone == other.tone && sharpen == other.sharpen && markup == other.markup && sameGeometry(other);
}

bool PaneroEditRecipe::sameGeometry(const PaneroEditRecipe &other) const
{
    return crop == other.crop && turns == other.turns && flipHorizontal == other.flipHorizontal
        && flipVertical == other.flipVertical && straighten == other.straighten
        && resizeWidth == other.resizeWidth && dpi == other.dpi
        // Noise reduction belongs to the stage before the tone.
        && noise == other.noise && colourNoise == other.colourNoise;
}

namespace
{
constexpr int maxSide = 32768;
// Whole-image processing in 16 bits per channel: about 1.5 GB at the peak.
constexpr qint64 maxPixels = 64LL * 1024 * 1024;
// Larger photos are saved in bands (render()); the decoder opens up to 256 MP.
constexpr qint64 maxSavePixels = 256LL * 1024 * 1024;

struct Rotation {
    double cosine;
    double sine;
};

Rotation rotation(int straighten)
{
    const double radians = qDegreesToRadians(straighten / 10.0);
    return {std::cos(radians), std::sin(radians)};
}

QSize orientedOf(const QSize &source, const PaneroEditRecipe &recipe)
{
    return recipe.turns % 2 ? source.transposed() : source;
}

/// The point @p p of the output (pixels of the oriented photo's box, origin
/// at its centre) in the unrotated photo's coordinates.
QPointF unrotate(const QPointF &p, const Rotation &r)
{
    return QPointF(p.x() * r.cosine + p.y() * r.sine, p.y() * r.cosine - p.x() * r.sine);
}

QPointF rotate(const QPointF &p, const Rotation &r)
{
    return QPointF(p.x() * r.cosine - p.y() * r.sine, p.x() * r.sine + p.y() * r.cosine);
}

/// Slack for rounding: a frame touching the photo's edge counts as inside.
constexpr double edgeSlack = 1e-6;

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

double cubic(double x)
{
    x = std::abs(x);
    if (x < 1)
        return ((1.5 * x - 2.5) * x) * x + 1;
    if (x < 2)
        return ((-0.5 * x + 2.5) * x - 4) * x + 2;
    return 0;
}

/// Reads a decoded photo's pixels as 16-bit RGBA without converting the
/// whole photo first: 8-bit photos stay 8-bit in memory (D-042).
struct SourceView {
    enum Kind { Wide, Narrow, NarrowPremultiplied };
    const uchar *bits = nullptr;
    qsizetype stride = 0;
    int width = 0;
    int height = 0;
    Kind kind = Wide;

    QRgba64 at(int x, int y) const
    {
        const uchar *row = bits + qsizetype(y) * stride;
        switch (kind) {
        case Narrow:
            return QRgba64::fromArgb32(reinterpret_cast<const QRgb *>(row)[x]);
        case NarrowPremultiplied:
            return QRgba64::fromArgb32(reinterpret_cast<const QRgb *>(row)[x]).unpremultiplied();
        default:
            return reinterpret_cast<const QRgba64 *>(row)[x];
        }
    }
};

/// @p image in a format SourceView reads; converts only other formats.
QImage readable(const QImage &image)
{
    switch (image.format()) {
    case QImage::Format_RGB32:
    case QImage::Format_ARGB32:
    case QImage::Format_ARGB32_Premultiplied:
    case QImage::Format_RGBA64:
        return image;
    default:
        return image.convertToFormat(QImage::Format_RGBA64);
    }
}

SourceView view(const QImage &image)
{
    SourceView v;
    v.bits = image.constBits();
    v.stride = image.bytesPerLine();
    v.width = image.width();
    v.height = image.height();
    v.kind = image.format() == QImage::Format_RGBA64           ? SourceView::Wide
        : image.format() == QImage::Format_ARGB32_Premultiplied ? SourceView::NarrowPremultiplied
                                                                : SourceView::Narrow;
    return v;
}

QRgba64 bicubic(const SourceView &image, double x, double y)
{
    const int left = int(std::floor(x));
    const int top = int(std::floor(y));
    Sample sum;
    for (int dy = -1; dy <= 2; ++dy) {
        const int row = qBound(0, top + dy, image.height - 1);
        const double vertical = cubic(y - top - dy);
        for (int dx = -1; dx <= 2; ++dx)
            sum.add(image.at(qBound(0, left + dx, image.width - 1), row), vertical * cubic(x - left - dx));
    }
    return sum.pixel();
}

QImage orient(const QImage &image, const PaneroEditRecipe &recipe, const QRect &area, bool clear)
{
    QImage output(area.size(), QImage::Format_RGBA64);
    if (output.isNull())
        return {};
    output.setColorSpace(image.colorSpace());
    const SourceView source = view(image);
    const Rotation turn = rotation(recipe.straighten);
    const QSize oriented = orientedOf(image.size(), recipe);
    // The output is rotated about the oriented photo's centre; @p area is in
    // the photo's pixels and may reach beyond it (the crop canvas).
    const QPointF center((oriented.width() - 1) / 2.0, (oriented.height() - 1) / 2.0);
    const double maxX = oriented.width() - 0.5;
    const double maxY = oriented.height() - 0.5;
    // Rows in parallel; output rows are addressed directly (scanLine() of
    // a shared QImage is not thread-safe), the source is only read.
    uchar *bits = output.bits();
    const qsizetype stride = output.bytesPerLine();
    QVector<int> rows(output.height());
    std::iota(rows.begin(), rows.end(), 0);
    QtConcurrent::blockingMap(rows, [&](int y) {
        auto *target = reinterpret_cast<QRgba64 *>(bits + y * stride);
        for (int x = 0; x < output.width(); ++x) {
            QPointF point = unrotate(QPointF(area.x() + x, area.y() + y) - center, turn) + center;
            if (clear && (point.x() < -0.5 || point.y() < -0.5 || point.x() > maxX || point.y() > maxY)) {
                target[x] = QRgba64::fromRgba64(0, 0, 0, 0);
                continue;
            }
            if (recipe.flipHorizontal)
                point.setX(oriented.width() - 1 - point.x());
            if (recipe.flipVertical)
                point.setY(oriented.height() - 1 - point.y());
            switch (recipe.turns) {
            case 1: point = QPointF(point.y(), source.height - 1 - point.x()); break;
            case 2: point = QPointF(source.width - 1 - point.x(), source.height - 1 - point.y()); break;
            case 3: point = QPointF(source.width - 1 - point.y(), point.x()); break;
            default: break;
            }
            target[x] = recipe.straighten ? bicubic(source, point.x(), point.y())
                                          : source.at(qBound(0, qRound(point.x()), source.width - 1),
                                                      qBound(0, qRound(point.y()), source.height - 1));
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

QSize PaneroImageOps::orientedSize(const QSize &source, const PaneroEditRecipe &recipe)
{
    return source.isEmpty() ? QSize() : orientedOf(source, recipe);
}

QRect PaneroImageOps::canvasArea(const QSize &oriented, int straighten)
{
    if (oriented.isEmpty())
        return {};
    const Rotation r = rotation(straighten);
    const double width = oriented.width() * std::abs(r.cosine) + oriented.height() * std::abs(r.sine);
    const double height = oriented.width() * std::abs(r.sine) + oriented.height() * std::abs(r.cosine);
    // Whole pixels around the photo's centre, so the photo itself is not resampled when level.
    const int padX = qMax(0, int(std::ceil((width - oriented.width()) / 2 - 1e-9)));
    const int padY = qMax(0, int(std::ceil((height - oriented.height()) / 2 - 1e-9)));
    return QRect(-padX, -padY, oriented.width() + 2 * padX, oriented.height() + 2 * padY);
}

bool PaneroImageOps::cropInside(const QSizeF &oriented, int straighten, const QRectF &crop)
{
    if (oriented.isEmpty() || crop.isEmpty())
        return false;
    const Rotation r = rotation(straighten);
    const QPointF center(0.5, 0.5);
    const double halfW = 0.5 * oriented.width() * (1 + edgeSlack);
    const double halfH = 0.5 * oriented.height() * (1 + edgeSlack);
    for (const QPointF &corner : {crop.topLeft(), crop.topRight(), crop.bottomLeft(), crop.bottomRight()}) {
        const QPointF relative = corner - center;
        const QPointF p = unrotate(QPointF(relative.x() * oriented.width(), relative.y() * oriented.height()), r);
        if (std::abs(p.x()) > halfW || std::abs(p.y()) > halfH)
            return false;
    }
    return true;
}

QRectF PaneroImageOps::fitInside(const QSizeF &oriented, int straighten, const QRectF &crop)
{
    if (oriented.isEmpty() || crop.isEmpty())
        return crop;
    if (cropInside(oriented, straighten, crop))
        return crop;
    const Rotation r = rotation(straighten);
    const double w = oriented.width();
    const double h = oriented.height();
    // In pixels around the photo's centre.
    QPointF middle((crop.center().x() - 0.5) * w, (crop.center().y() - 0.5) * h);
    QPointF level = unrotate(middle, r);
    // A centre outside the photo moves onto it first.
    const double inset = 0.49;
    if (std::abs(level.x()) > inset * w || std::abs(level.y()) > inset * h) {
        level = QPointF(qBound(-inset * w, level.x(), inset * w), qBound(-inset * h, level.y(), inset * h));
        middle = rotate(level, r);
    }
    const double a = crop.width() * w / 2;
    const double b = crop.height() * h / 2;
    // Each corner middle + k·(±a, ±b) must stay inside: |u| ≤ w/2, |v| ≤ h/2.
    double k = 1.0;
    for (int sx : {-1, 1}) {
        for (int sy : {-1, 1}) {
            const QPointF step = unrotate(QPointF(sx * a, sy * b), r);
            if (std::abs(step.x()) > 1e-12)
                k = qMin(k, (w / 2 - (step.x() > 0 ? level.x() : -level.x())) / std::abs(step.x()));
            if (std::abs(step.y()) > 1e-12)
                k = qMin(k, (h / 2 - (step.y() > 0 ? level.y() : -level.y())) / std::abs(step.y()));
        }
    }
    k = qMax(k, 1e-4);
    const QSizeF size(crop.width() * k, crop.height() * k);
    const QPointF centre(0.5 + middle.x() / w, 0.5 + middle.y() / h);
    return QRectF(centre - QPointF(size.width() / 2, size.height() / 2), size);
}

QRectF PaneroImageOps::largestCrop(const QSizeF &oriented, int straighten, double ratio)
{
    QRectF full(0, 0, 1, 1);
    if (ratio > 0 && !oriented.isEmpty()) {
        // The largest frame of that ratio in the level photo; turning then shrinks it about the centre.
        const double relative = ratio * oriented.height() / oriented.width();
        const double width = qMin(1.0, relative);
        const double height = width / relative;
        full = QRectF(0.5 - width / 2, 0.5 - height / 2, width, height);
    }
    return fitInside(oriented, straighten, full);
}

QRectF PaneroImageOps::limitCrop(const QSizeF &oriented, int straighten, const QRectF &from, const QRectF &to)
{
    if (cropInside(oriented, straighten, to))
        return to;
    if (!cropInside(oriented, straighten, from))
        return fitInside(oriented, straighten, from);
    // The corners move in straight lines and the photo is convex, so the
    // frames that fit form one stretch of the way: find its end.
    auto at = [&](double t) {
        return QRectF(from.left() + (to.left() - from.left()) * t, from.top() + (to.top() - from.top()) * t,
                      from.width() + (to.width() - from.width()) * t, from.height() + (to.height() - from.height()) * t);
    };
    double low = 0;
    double high = 1;
    for (int i = 0; i < 24; ++i) {
        const double middle = (low + high) / 2;
        if (cropInside(oriented, straighten, at(middle)))
            low = middle;
        else
            high = middle;
    }
    return at(low);
}

QRect PaneroImageOps::cropPixels(const QSize &oriented, const QRectF &crop)
{
    // Rounded inwards (with a little tolerance), so a frame on the photo's edge takes no pixel from outside.
    const int left = int(std::ceil(crop.left() * oriented.width() - 0.01));
    const int top = int(std::ceil(crop.top() * oriented.height() - 0.01));
    const int right = qMax(left + 1, int(std::floor(crop.right() * oriented.width() + 0.01)));
    const int bottom = qMax(top + 1, int(std::floor(crop.bottom() * oriented.height() + 0.01)));
    return QRect(left, top, right - left, bottom - top);
}

QRect PaneroImageOps::cropArea(const QSize &source, const PaneroEditRecipe &recipe)
{
    const QSize oriented = orientedSize(source, recipe);
    if (oriented.isEmpty())
        return {};
    return cropPixels(oriented, fitInside(oriented, recipe.straighten, recipe.crop));
}

QRectF PaneroImageOps::fitRatio(const QRectF &crop, const QSize &oriented, double ratio)
{
    if (ratio <= 0 || oriented.isEmpty())
        return crop;
    const double relative = ratio * oriented.height() / oriented.width();
    const double width = qMin(crop.width(), crop.height() * relative);
    const double height = width / relative;
    return QRectF(crop.center() - QPointF(width / 2, height / 2), QSizeF(width, height));
}

PaneroEditRecipe PaneroImageOps::adapt(const PaneroEditRecipe &recipe, const QSize &oldSize, const QSize &newSize)
{
    auto result = recipe;
    if (qint64(oldSize.width()) * newSize.height() == qint64(newSize.width()) * oldSize.height())
        return result;
    const QSize oldOriented = orientedSize(oldSize, recipe);
    const QSize newOriented = orientedSize(newSize, recipe);
    // An uncropped edit stays uncropped.
    const QRectF whole = largestCrop(oldOriented, recipe.straighten, 0);
    const QRectF old = fitInside(oldOriented, recipe.straighten, recipe.crop);
    if (qAbs(old.left() - whole.left()) < 1e-6 && qAbs(old.top() - whole.top()) < 1e-6
        && qAbs(old.width() - whole.width()) < 1e-6 && qAbs(old.height() - whole.height()) < 1e-6) {
        result.crop = largestCrop(newOriented, recipe.straighten, 0);
        return result;
    }
    // Another shape: the largest frame of the edit's crop ratio.
    const QRect pixels = cropPixels(oldOriented, old);
    result.crop = largestCrop(newOriented, recipe.straighten, double(pixels.width()) / pixels.height());
    return result;
}

bool PaneroImageOps::savableSize(const QSize &size)
{
    return !size.isEmpty() && size.width() <= maxSide && size.height() <= maxSide
           && qint64(size.width()) * size.height() <= maxSavePixels;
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
    const QSize crop = cropArea(source, recipe).size();
    if (recipe.resizeWidth <= 0 || recipe.resizeWidth == crop.width())
        return crop;
    return QSize(recipe.resizeWidth, qMax(1, qRound(double(recipe.resizeWidth) * crop.height() / crop.width())));
}

QImage PaneroImageOps::geometry(const QImage &image, const PaneroEditRecipe &recipe, bool showCropCanvas, const QSize &limit)
{
    if (image.isNull())
        return {};
    const QSize oriented = orientedSize(image.size(), recipe);
    // The crop canvas is the whole turned photo; outside it is transparent.
    const QRect area = showCropCanvas ? canvasArea(oriented, recipe.straighten) : cropArea(image.size(), recipe);
    const QImage source = readable(image);
    if (source.isNull())
        return {};
    auto output = orient(source, recipe, area, showCropCanvas && recipe.straighten);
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

QRectF PaneroImageOps::markupFrame(const QSize &source, const PaneroEditRecipe &recipe, const QSize &output, bool showCropCanvas)
{
    if (source.isEmpty() || output.isEmpty())
        return {};
    const QSize oriented = orientedSize(source, recipe);
    const QRect area = showCropCanvas ? canvasArea(oriented, recipe.straighten) : cropArea(source, recipe);
    if (area.isEmpty())
        return {};
    const double x = double(output.width()) / area.width();
    const double y = double(output.height()) / area.height();
    return QRectF(-area.x() * x, -area.y() * y, oriented.width() * x, oriented.height() * y);
}

void PaneroImageOps::applyMarkup(QImage &image, const QSize &source, const PaneroEditRecipe &recipe, bool showCropCanvas, double photoPixel)
{
    if (recipe.markup.isEmpty() || image.isNull())
        return;
    const QRectF frame = markupFrame(source, recipe, image.size(), showCropCanvas);
    if (frame.isEmpty())
        return;
    // the blurred areas take the finished photo's pixels, not other items'
    const QImage pixels = image.copy();
    QPainter painter(&image);
    PaneroMarkupOps::paint(painter, frame, recipe.markup, pixels, QRectF(image.rect()), photoPixel);
}

QImage PaneroImageOps::apply(const QImage &image, const PaneroEditRecipe &recipe, bool showCropCanvas, const QSize &limit)
{
    QImage output = geometry(image, recipe, showCropCanvas, limit);
    applyNoise(output, recipe.noise, recipe.colourNoise);
    applyTone(output, recipe.tone);
    applySharpen(output, recipe.sharpen);
    applyMarkup(output, image.size(), recipe, showCropCanvas);
    return output;
}

void PaneroImageOps::applyNoise(QImage &image, int luminance, int colour)
{
    if ((luminance <= 0 && colour <= 0) || image.isNull())
        return;
    if (image.format() != QImage::Format_RGBA64)
        image = image.convertToFormat(QImage::Format_RGBA64);
    const int width = image.width();
    const int height = image.height();
    const qsizetype size = qsizetype(width) * height;
    // Brightness and two colour differences (Rec. 709), 0…1.
    QVector<float> lum(size), blue(size), red(size);
    uchar *bits = image.bits();
    const qsizetype stride = image.bytesPerLine();
    QVector<int> rows(height);
    std::iota(rows.begin(), rows.end(), 0);
    QtConcurrent::blockingMap(rows, [&](int y) {
        const auto *pixels = reinterpret_cast<const QRgba64 *>(bits + y * stride);
        for (int x = 0; x < width; ++x) {
            const float r = pixels[x].red() / 65535.0f, g = pixels[x].green() / 65535.0f, b = pixels[x].blue() / 65535.0f;
            const float yy = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            const qsizetype i = qsizetype(y) * width + x;
            lum[i] = yy;
            blue[i] = b - yy;
            red[i] = r - yy;
        }
    });
    if (colour > 0) {
        // Colour: two box blurs of the colour differences (close to a Gaussian).
        const int radius = 1 + colour * 6 / 100;
        QVector<float> scratch(size);
        auto blur = [&](QVector<float> &plane) {
            for (int pass = 0; pass < 2; ++pass) {
                QtConcurrent::blockingMap(rows, [&](int y) {
                    const float *in = plane.constData() + qsizetype(y) * width;
                    float *out = scratch.data() + qsizetype(y) * width;
                    double sum = 0;
                    for (int x = -radius; x <= radius; ++x)
                        sum += in[qBound(0, x, width - 1)];
                    for (int x = 0; x < width; ++x) {
                        out[x] = float(sum / (2 * radius + 1));
                        sum += in[qMin(width - 1, x + radius + 1)] - in[qMax(0, x - radius)];
                    }
                });
                QVector<int> columns(width);
                std::iota(columns.begin(), columns.end(), 0);
                QtConcurrent::blockingMap(columns, [&](int x) {
                    double sum = 0;
                    for (int y = -radius; y <= radius; ++y)
                        sum += scratch.at(qsizetype(qBound(0, y, height - 1)) * width + x);
                    for (int y = 0; y < height; ++y) {
                        plane[qsizetype(y) * width + x] = float(sum / (2 * radius + 1));
                        sum += scratch.at(qsizetype(qMin(height - 1, y + radius + 1)) * width + x)
                            - scratch.at(qsizetype(qMax(0, y - radius)) * width + x);
                    }
                });
            }
        };
        blur(blue);
        blur(red);
    }
    QVector<float> smooth;
    if (luminance > 0) {
        // Brightness: a 5×5 bilateral filter; neighbours much brighter or
        // darker (an edge) count little, so edges stay sharp.
        const float range = 0.012f + luminance / 100.0f * 0.06f;
        const float mix = qMin(1.0f, luminance / 40.0f);
        float spatial[5][5];
        for (int dy = -2; dy <= 2; ++dy)
            for (int dx = -2; dx <= 2; ++dx)
                spatial[dy + 2][dx + 2] = std::exp(-(dx * dx + dy * dy) / (2 * 1.5f * 1.5f));
        // exp(−d²/2σ²) for d in 0…1 in 1024 steps.
        QVector<float> rangeWeight(1025);
        for (int i = 0; i <= 1024; ++i) {
            const float d = i / 1024.0f;
            rangeWeight[i] = std::exp(-(d * d) / (2 * range * range));
        }
        smooth.resize(size);
        QtConcurrent::blockingMap(rows, [&](int y) {
            for (int x = 0; x < width; ++x) {
                const float centre = lum.at(qsizetype(y) * width + x);
                float sum = 0, weights = 0;
                for (int dy = -2; dy <= 2; ++dy) {
                    const float *row = lum.constData() + qsizetype(qBound(0, y + dy, height - 1)) * width;
                    for (int dx = -2; dx <= 2; ++dx) {
                        const float value = row[qBound(0, x + dx, width - 1)];
                        const float w = spatial[dy + 2][dx + 2] * rangeWeight.at(qMin(1024, int(std::abs(value - centre) * 1024)));
                        sum += w * value;
                        weights += w;
                    }
                }
                smooth[qsizetype(y) * width + x] = centre + (sum / weights - centre) * mix;
            }
        });
    }
    const QVector<float> &finalLum = luminance > 0 ? smooth : lum;
    QtConcurrent::blockingMap(rows, [&](int y) {
        auto *pixels = reinterpret_cast<QRgba64 *>(bits + y * stride);
        for (int x = 0; x < width; ++x) {
            const qsizetype i = qsizetype(y) * width + x;
            const float yy = finalLum.at(i);
            const float r = yy + red.at(i);
            const float b = yy + blue.at(i);
            const float g = (yy - 0.2126f * r - 0.0722f * b) / 0.7152f;
            auto code = [](float v) { return quint16(qBound(0.0f, v * 65535.0f + 0.5f, 65535.0f)); };
            pixels[x] = QRgba64::fromRgba64(code(r), code(g), code(b), pixels[x].alpha());
        }
    });
}

void PaneroImageOps::applySharpen(QImage &image, int amount)
{
    if (amount <= 0 || image.isNull() || image.width() < 3 || image.height() < 3)
        return;
    if (image.format() != QImage::Format_RGBA64)
        image = image.convertToFormat(QImage::Format_RGBA64);
    // A 3×3 binomial blur of the original rows; each output row reads only
    // the copy, so rows can run in parallel.
    const QImage source = image.copy();
    const float strength = amount / 100.0f * 1.6f;
    const int width = image.width();
    const int height = image.height();
    uchar *bits = image.bits();
    const qsizetype stride = image.bytesPerLine();
    QVector<int> rows(height);
    std::iota(rows.begin(), rows.end(), 0);
    QtConcurrent::blockingMap(rows, [&](int y) {
        const QRgba64 *lines[3] = {line(source, qMax(0, y - 1)), line(source, y), line(source, qMin(height - 1, y + 1))};
        auto *target = reinterpret_cast<QRgba64 *>(bits + y * stride);
        for (int x = 0; x < width; ++x) {
            const int left = qMax(0, x - 1);
            const int right = qMin(width - 1, x + 1);
            float blur[3] = {0, 0, 0};
            static constexpr float weights[3] = {1, 2, 1};
            for (int row = 0; row < 3; ++row) {
                const QRgba64 a = lines[row][left], b = lines[row][x], c = lines[row][right];
                const float w = weights[row];
                blur[0] += w * (a.red() + 2.0f * b.red() + c.red());
                blur[1] += w * (a.green() + 2.0f * b.green() + c.green());
                blur[2] += w * (a.blue() + 2.0f * b.blue() + c.blue());
            }
            const QRgba64 centre = lines[1][x];
            auto sharp = [strength](float value, float blurred) {
                return quint16(qBound(0.0f, value + strength * (value - blurred / 16), 65535.0f));
            };
            target[x] = QRgba64::fromRgba64(sharp(centre.red(), blur[0]), sharp(centre.green(), blur[1]),
                                            sharp(centre.blue(), blur[2]), centre.alpha());
        }
    });
}

namespace
{
/// Brightness percentiles (0…1, sRGB-coded luminance) of @p image after @p tone.
struct Spread {
    double low = 0; ///< 0.5 %
    double middle = 0.5;
    double high = 1; ///< 99.5 %
    double bright = 0; ///< share above 0.95
    double dark = 0; ///< share below 0.08
};

Spread spread(const QImage &image, const PaneroTone &tone)
{
    QImage toned = image;
    PaneroImageOps::applyTone(toned, tone);
    const QImage pixels = toned.convertToFormat(QImage::Format_RGB32);
    QVector<int> bins(256, 0);
    int total = 0;
    for (int y = 0; y < pixels.height(); ++y) {
        const auto *row = reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
        for (int x = 0; x < pixels.width(); ++x) {
            ++bins[qBound(0, qRound(0.2126 * qRed(row[x]) + 0.7152 * qGreen(row[x]) + 0.0722 * qBlue(row[x])), 255)];
            ++total;
        }
    }
    Spread result;
    if (total == 0)
        return result;
    auto at = [&](double share) {
        int seen = 0;
        for (int i = 0; i < 256; ++i) {
            seen += bins.at(i);
            if (seen >= share * total)
                return i / 255.0;
        }
        return 1.0;
    };
    result.low = at(0.005);
    result.middle = at(0.5);
    result.high = at(0.995);
    int bright = 0;
    int dark = 0;
    for (int i = 0; i < 256; ++i) {
        if (i > 242)
            bright += bins.at(i);
        if (i < 20)
            dark += bins.at(i);
    }
    result.bright = double(bright) / total;
    result.dark = double(dark) / total;
    return result;
}

QImage analysisCopy(const QImage &image)
{
    QImage small = image.width() > 256 || image.height() > 256 ? image.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                                                               : image;
    return small.convertToFormat(QImage::Format_RGBA64);
}

/// The value in [@p low, @p high] where @p rising(value) crosses @p target,
/// for a rising function.
template<typename Rising>
int solve(int low, int high, double target, Rising rising)
{
    for (int i = 0; i < 9 && low < high; ++i) {
        const int middle = (low + high) / 2;
        if (rising(middle) < target)
            low = middle + 1;
        else
            high = middle;
    }
    return low;
}
}

PaneroTone PaneroImageOps::autoLight(const QImage &image, const PaneroTone &current)
{
    PaneroTone tone = current;
    tone.exposure = tone.highlights = tone.shadows = tone.whites = tone.blacks = 0;
    if (image.isNull())
        return tone;
    const QImage small = analysisCopy(image);
    // Exposure brings the middle brightness near a mid grey, at most ±2 stops.
    tone.exposure = solve(-200, 200, 0.46, [&](int value) {
        PaneroTone probe = tone;
        probe.exposure = value;
        return spread(small, probe).middle;
    });
    // Large bright or dark areas get their detail back.
    Spread now = spread(small, tone);
    tone.highlights = -qBound(0, qRound(now.bright * 300), 60);
    tone.shadows = qBound(0, qRound(now.dark * 250), 45);
    now = spread(small, tone);
    // The brightest and darkest pixels reach white and black.
    if (now.high < 0.94)
        tone.whites = solve(0, 80, 0.95, [&](int value) {
            PaneroTone probe = tone;
            probe.whites = value;
            return spread(small, probe).high;
        });
    if (now.low > 0.05)
        tone.blacks = -solve(0, 80, -0.03, [&](int value) {
            PaneroTone probe = tone;
            probe.blacks = -value;
            return -spread(small, probe).low;
        });
    return tone;
}

PaneroTone PaneroImageOps::autoColour(const QImage &image, const PaneroTone &current)
{
    PaneroTone tone = current;
    tone.temperature = tone.tint = 0;
    if (image.isNull())
        return tone;
    const QImage small = analysisCopy(image);
    const LinearTables &tables = linearTables();
    // The average of the mid-tones (grey world), weighted to the less
    // colourful pixels, which are most likely neutral in the scene.
    double sum[3] = {0, 0, 0};
    double weightSum = 0;
    double purity = 0;
    int counted = 0;
    for (int y = 0; y < small.height(); ++y) {
        const auto *row = reinterpret_cast<const QRgba64 *>(small.constScanLine(y));
        for (int x = 0; x < small.width(); ++x) {
            const double r = tables.toLinear.at(row[x].red());
            const double g = tables.toLinear.at(row[x].green());
            const double b = tables.toLinear.at(row[x].blue());
            const double luminance = 0.2126 * r + 0.7152 * g + 0.0722 * b;
            if (luminance < 0.02 || luminance > 0.85)
                continue;
            const double high = std::max({r, g, b});
            const double low = std::min({r, g, b});
            const double colourful = high > 0 ? (high - low) / high : 0;
            purity += colourful;
            ++counted;
            const double weight = 1 - colourful;
            sum[0] += r * weight;
            sum[1] += g * weight;
            sum[2] += b * weight;
            weightSum += weight;
        }
    }
    if (weightSum <= 0 || sum[0] <= 0 || sum[1] <= 0 || sum[2] <= 0)
        return tone;
    // applyTone's gains: red/blue = e^(2·warm), green/√(red·blue) = e^(−1.5·magenta).
    // Three quarters of the full correction keeps a sunset warm.
    const double warm = 0.5 * std::log(sum[2] / sum[0]) * 0.75;
    const double magenta = (2.0 / 3.0) * std::log(sum[1] / std::sqrt(sum[0] * sum[2])) * 0.75;
    tone.temperature = qBound(-100, qRound(warm / 0.35 * 100), 100);
    tone.tint = qBound(-100, qRound(magenta / 0.25 * 100), 100);
    // Muted photos get a little more colour.
    const double meanPurity = counted ? purity / counted : 1;
    if (current.vibrance == 0)
        tone.vibrance = meanPurity < 0.15 ? 20 : meanPurity < 0.3 ? 10 : 0;
    return tone;
}

namespace
{
/// Rows a band needs beyond its own for the filters after it: the colour
/// noise blur (2 × 7), the noise filter (2) and Sharpen (1).
constexpr int bandMargin = 18;

void storeRow(const QRgba64 *from, QImage &to, int y)
{
    uchar *row = to.scanLine(y);
    const int width = to.width();
    switch (to.format()) {
    case QImage::Format_RGBA64:
        std::memcpy(row, from, size_t(width) * sizeof(QRgba64));
        break;
    case QImage::Format_ARGB32:
        for (int x = 0; x < width; ++x)
            reinterpret_cast<QRgb *>(row)[x] = from[x].toArgb32();
        break;
    default:
        for (int x = 0; x < width; ++x)
            reinterpret_cast<QRgb *>(row)[x] = 0xff000000u | (from[x].toArgb32() & 0xffffffu);
        break;
    }
}
}

QImage PaneroImageOps::render(const QImage &image, const PaneroEditRecipe &recipe, int bandRows)
{
    if (image.isNull())
        return {};
    const QRect crop = cropArea(image.size(), recipe);
    const QSize output = outputSize(image.size(), recipe);
    const bool large = qint64(image.width()) * image.height() > maxPixels || qint64(crop.width()) * crop.height() > maxPixels
        || !validSize(output);
    if (!large && bandRows <= 0)
        return apply(image, recipe);
    if (!savableSize(output) || !savableSize(crop.size()))
        return {};
    const QImage source = readable(image);
    // The result keeps the photo's depth: 16-bit photos stay 16-bit.
    const QImage::Format format = source.format() == QImage::Format_RGBA64 ? QImage::Format_RGBA64
        : source.hasAlphaChannel()                                         ? QImage::Format_ARGB32
                                                                            : QImage::Format_RGB32;
    const bool resized = output != crop.size();
    if (resized && qint64(output.width()) * output.height() > qint64(crop.width()) * crop.height())
        return {}; // enlarging beyond 64 megapixels is not supported
    // Without a resize the bands are finished in place; with one, the turned
    // and cropped photo is made first, then made smaller and finished whole.
    PaneroEditRecipe stage = recipe;
    stage.resizeWidth = 0;
    QImage result(crop.size(), format);
    if (result.isNull())
        return {};
    result.setColorSpace(source.colorSpace());
    const int rows = bandRows > 0 ? bandRows : 512;
    for (int top = 0; top < crop.height(); top += rows) {
        const int bottom = qMin(crop.height(), top + rows);
        const int from = resized ? top : qMax(0, top - bandMargin);
        const int to = resized ? bottom : qMin(crop.height(), bottom + bandMargin);
        QImage band = orient(source, stage, QRect(crop.x(), crop.y() + from, crop.width(), to - from), false);
        if (band.isNull())
            return {};
        if (!resized) {
            // The band carries bandMargin rows of its neighbours, so the
            // filters give its own rows exactly what the whole photo would.
            applyNoise(band, recipe.noise, recipe.colourNoise);
            applyTone(band, recipe.tone);
            applySharpen(band, recipe.sharpen);
        }
        for (int y = top; y < bottom; ++y)
            storeRow(reinterpret_cast<const QRgba64 *>(band.constScanLine(y - from)), result, y);
    }
    if (resized) {
        // Qt's smooth scaling averages areas, which suits shrinking; the
        // smaller photo is then finished in one piece.
        result = result.scaled(output, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (result.isNull() || !validSize(output))
            return {};
        result = result.convertToFormat(QImage::Format_RGBA64);
        applyNoise(result, recipe.noise, recipe.colourNoise);
        applyTone(result, recipe.tone);
        applySharpen(result, recipe.sharpen);
    }
    applyMarkup(result, image.size(), recipe);
    if (recipe.dpi > 0) {
        result.setDotsPerMeterX(qRound(recipe.dpi / 0.0254));
        result.setDotsPerMeterY(result.dotsPerMeterX());
    }
    return result;
}

PaneroEditRecipe PaneroImageOps::turned(const PaneroEditRecipe &recipe, int step)
{
    PaneroEditRecipe result = recipe;
    result.turns = (recipe.turns + step + 4) % 4;
    qSwap(result.flipHorizontal, result.flipVertical);
    const QRectF rect = recipe.crop;
    result.crop = step > 0 ? QRectF(1 - rect.bottom(), rect.left(), rect.height(), rect.width())
                           : QRectF(rect.top(), 1 - rect.right(), rect.height(), rect.width());
    // the markup turns with the photo; text stays upright at its turned corner
    for (PaneroMarkupItem &item : result.markup) {
        for (QPointF &point : item.points)
            point = step > 0 ? QPointF(1 - point.y(), point.x()) : QPointF(point.y(), 1 - point.x());
    }
    return result;
}

PaneroEditRecipe PaneroImageOps::flipped(const PaneroEditRecipe &recipe, bool horizontal)
{
    PaneroEditRecipe result = recipe;
    const QRectF rect = recipe.crop;
    if (horizontal) {
        result.flipHorizontal = !recipe.flipHorizontal;
        result.crop = QRectF(1 - rect.right(), rect.top(), rect.width(), rect.height());
    } else {
        result.flipVertical = !recipe.flipVertical;
        result.crop = QRectF(rect.left(), 1 - rect.bottom(), rect.width(), rect.height());
    }
    for (PaneroMarkupItem &item : result.markup) {
        for (QPointF &point : item.points)
            point = horizontal ? QPointF(1 - point.x(), point.y()) : QPointF(point.x(), 1 - point.y());
        if (!qFuzzyIsNull(item.angle))
            item.angle = -item.angle;
    }
    result.straighten = -recipe.straighten;
    return result;
}

PaneroEditRecipe PaneroImageOps::straightened(const PaneroEditRecipe &recipe, const QSize &source, int straighten)
{
    PaneroEditRecipe result = recipe;
    result.markup = PaneroMarkupOps::rotated(recipe.markup, (straighten - recipe.straighten) / 10.0, orientedSize(source, recipe));
    result.straighten = straighten;
    return result;
}

PaneroEditRecipe PaneroImageOps::withGeometryOf(const PaneroEditRecipe &recipe, const PaneroEditRecipe &other, const QSize &source)
{
    PaneroEditRecipe result = recipe;
    if (!recipe.markup.isEmpty()) {
        // back to the photo as it is in the file, then the other way there
        result = straightened(result, source, 0);
        if (result.flipHorizontal)
            result = flipped(result, true);
        if (result.flipVertical)
            result = flipped(result, false);
        while (result.turns)
            result = turned(result, -1);
        for (int i = 0; i < other.turns; ++i)
            result = turned(result, 1);
        if (other.flipHorizontal)
            result = flipped(result, true);
        if (other.flipVertical)
            result = flipped(result, false);
        result = straightened(result, source, other.straighten);
    }
    result.turns = other.turns;
    result.flipHorizontal = other.flipHorizontal;
    result.flipVertical = other.flipVertical;
    result.straighten = other.straighten;
    result.crop = other.crop;
    return result;
}

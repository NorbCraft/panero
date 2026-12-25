/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromarkup.h"

#include <QFont>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>

#include <cmath>

namespace
{
const char *const kindNames[] = {"arrow", "rectangle", "ellipse", "text", "highlight", "blur", "pixelate"};

double shortEdge(const QSizeF &size)
{
    return qMax(1.0, qMin(size.width(), size.height()));
}

QPointF toTarget(const QPointF &unit, const QRectF &target)
{
    return QPointF(target.left() + unit.x() * target.width(), target.top() + unit.y() * target.height());
}

QFont textFont(const PaneroMarkupItem &item, const QSizeF &size)
{
    QFont font;
    font.setBold(true);
    font.setPixelSize(qMax(6, int(std::lround(PaneroMarkupOps::textSize(item, size)))));
    return font;
}

QStringList lines(const QString &text)
{
    return text.split(QLatin1Char('\n'));
}

/// @p area of @p source blurred or in blocks of about @p step pixels. Both start from the mean of
/// each block; nothing finer than that is left in the result.
QImage obscured(const QImage &source, const QRect &area, double step, bool pixelate)
{
    const QImage part = source.copy(area);
    const QSize small(qMax(1, int(area.width() / step)), qMax(1, int(area.height() / step)));
    const QImage means = part.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (pixelate)
        return means.scaled(part.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
    // in two steps: no blocks show through the blur
    return means.scaled(small * 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).scaled(part.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

/// Kinds that are a box between two corners.
bool isBox(const PaneroMarkupItem &item)
{
    switch (item.kind) {
    case PaneroMarkupItem::Kind::Rectangle:
    case PaneroMarkupItem::Kind::Ellipse:
    case PaneroMarkupItem::Kind::Blur:
    case PaneroMarkupItem::Kind::Pixelate:
        return item.points.size() >= 2;
    default:
        return false;
    }
}

QPointF turnedPoint(const QPointF &point, const QPointF &centre, double degrees)
{
    const double radians = degrees * M_PI / 180.0;
    const QPointF p = point - centre;
    return centre + QPointF(p.x() * std::cos(radians) - p.y() * std::sin(radians), p.x() * std::sin(radians) + p.y() * std::cos(radians));
}

/// The four corners of a box item in the pixels of @p target.
QPolygonF corners(const PaneroMarkupItem &item, const QRectF &target)
{
    const QRectF box = QRectF(toTarget(item.points.at(0), target), toTarget(item.points.at(1), target)).normalized();
    QPolygonF polygon;
    for (const QPointF &corner : {box.topLeft(), box.topRight(), box.bottomRight(), box.bottomLeft()})
        polygon << (qFuzzyIsNull(item.angle) ? corner : turnedPoint(corner, box.center(), item.angle));
    return polygon;
}

/// The arrow's head: a filled triangle at @p head pointing away from @p tail.
QPolygonF arrowHead(const QPointF &tail, const QPointF &head, double width)
{
    const QLineF line(head, tail);
    if (line.length() < 1)
        return QPolygonF();
    const double length = qMax(8.0, width * 4.5);
    const double angle = std::atan2(tail.y() - head.y(), tail.x() - head.x());
    const double spread = 0.45;
    QPolygonF tip;
    tip << head << head + QPointF(std::cos(angle + spread) * length, std::sin(angle + spread) * length)
        << head + QPointF(std::cos(angle - spread) * length, std::sin(angle - spread) * length);
    return tip;
}

double segmentDistance(const QPointF &point, const QPointF &a, const QPointF &b)
{
    const QPointF ab = b - a;
    const double length = QPointF::dotProduct(ab, ab);
    if (length <= 0)
        return QLineF(point, a).length();
    const double t = qBound(0.0, QPointF::dotProduct(point - a, ab) / length, 1.0);
    return QLineF(point, a + t * ab).length();
}
}

bool PaneroMarkupItem::operator==(const PaneroMarkupItem &other) const
{
    return kind == other.kind && points == other.points && colour == other.colour && width == other.width && text == other.text
        && qAbs(angle - other.angle) < 1e-9;
}

double PaneroMarkupOps::lineWidth(const PaneroMarkupItem &item, const QSizeF &size)
{
    static const double fractions[] = {0.003, 0.006, 0.011};
    double width = shortEdge(size) * fractions[qBound(1, item.width, 3) - 1];
    if (item.kind == PaneroMarkupItem::Kind::Highlight)
        width *= 4;
    return qMax(1.5, width);
}

double PaneroMarkupOps::textSize(const PaneroMarkupItem &item, const QSizeF &size)
{
    static const double fractions[] = {0.03, 0.045, 0.07};
    return qMax(6.0, shortEdge(size) * fractions[qBound(1, item.width, 3) - 1]);
}

QRectF PaneroMarkupOps::bounds(const PaneroMarkupItem &item, const QSizeF &size)
{
    if (item.points.isEmpty())
        return QRectF();
    if (item.kind == PaneroMarkupItem::Kind::Text) {
        const QFontMetricsF metrics(textFont(item, size));
        double width = 0;
        const QStringList all = lines(item.text);
        for (const QString &line : all)
            width = qMax(width, metrics.horizontalAdvance(line));
        const double height = metrics.lineSpacing() * all.size();
        return QRectF(item.points.first(), QSizeF(width / qMax(1.0, size.width()), height / qMax(1.0, size.height())));
    }
    if (isBox(item) && !qFuzzyIsNull(item.angle) && !size.isEmpty()) {
        const QRectF box = corners(item, QRectF(QPointF(), size)).boundingRect();
        return QRectF(box.left() / size.width(), box.top() / size.height(), box.width() / size.width(), box.height() / size.height());
    }
    // QRectF::united skips empty rectangles, so the corners by hand
    QPointF low = item.points.first();
    QPointF high = low;
    for (const QPointF &point : item.points) {
        low = QPointF(qMin(low.x(), point.x()), qMin(low.y(), point.y()));
        high = QPointF(qMax(high.x(), point.x()), qMax(high.y(), point.y()));
    }
    return QRectF(low, high);
}

int PaneroMarkupOps::itemAt(const PaneroMarkup &items, const QPointF &point, const QSizeF &size)
{
    const QPointF at(point.x() * size.width(), point.y() * size.height());
    const auto pixels = [&size](const QPointF &unit) {
        return QPointF(unit.x() * size.width(), unit.y() * size.height());
    };
    for (int i = int(items.size()) - 1; i >= 0; --i) {
        const PaneroMarkupItem &item = items.at(i);
        const double tolerance = 6 + lineWidth(item, size) / 2;
        if (item.kind == PaneroMarkupItem::Kind::Arrow || item.kind == PaneroMarkupItem::Kind::Highlight) {
            for (int p = 1; p < item.points.size(); ++p) {
                if (segmentDistance(at, pixels(item.points.at(p - 1)), pixels(item.points.at(p))) <= tolerance)
                    return i;
            }
            continue;
        }
        const QRectF box = bounds(item, size);
        const QRectF inPixels(pixels(box.topLeft()), pixels(box.bottomRight()));
        if (inPixels.adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(at))
            return i;
    }
    return -1;
}

PaneroMarkupItem PaneroMarkupOps::moved(const PaneroMarkupItem &item, const QPointF &offset)
{
    PaneroMarkupItem result = item;
    for (QPointF &point : result.points)
        point += offset;
    return result;
}

PaneroMarkup PaneroMarkupOps::rotated(const PaneroMarkup &items, double degrees, const QSizeF &size)
{
    if (qFuzzyIsNull(degrees) || size.isEmpty())
        return items;
    const QPointF centre(size.width() / 2, size.height() / 2);
    // a distance in frame units is another one across than down: turned in pixels
    const auto turned = [&](const QPointF &unit) {
        const QPointF point = turnedPoint(QPointF(unit.x() * size.width(), unit.y() * size.height()), centre, degrees);
        return QPointF(point.x() / size.width(), point.y() / size.height());
    };
    PaneroMarkup result = items;
    for (PaneroMarkupItem &item : result) {
        if (item.points.isEmpty())
            continue;
        if (isBox(item) || item.kind == PaneroMarkupItem::Kind::Text) {
            const QPointF middle = isBox(item) ? (item.points.at(0) + item.points.at(1)) / 2 : bounds(item, size).center();
            item = moved(item, turned(middle) - middle);
            if (isBox(item))
                item.angle += degrees;
            if (qAbs(item.angle) < 1e-9)
                item.angle = 0;
            continue;
        }
        for (QPointF &point : item.points)
            point = turned(point);
    }
    return result;
}

void PaneroMarkupOps::paint(QPainter &painter, const QRectF &target, const PaneroMarkup &items, const QImage &source, const QRectF &sourceArea,
                            double photoPixel)
{
    if (items.isEmpty() || target.isEmpty())
        return;
    const QRectF shown = sourceArea.isEmpty() ? target : sourceArea;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QSizeF size = target.size();
    for (const PaneroMarkupItem &item : items) {
        if (item.points.isEmpty())
            continue;
        const double width = lineWidth(item, size);
        QPen pen(item.colour, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        switch (item.kind) {
        case PaneroMarkupItem::Kind::Blur:
        case PaneroMarkupItem::Kind::Pixelate: {
            if (item.points.size() < 2 || source.isNull() || shown.isEmpty())
                break;
            // the area on the painter, then in the source's pixels
            const QPolygonF covered = corners(item, target);
            const QRectF on = covered.boundingRect().intersected(shown);
            const double sx = source.width() / shown.width();
            const double sy = source.height() / shown.height();
            const QRect area = QRect(QPoint(int(std::floor((on.left() - shown.left()) * sx)), int(std::floor((on.top() - shown.top()) * sy))),
                                     QPoint(int(std::ceil((on.right() - shown.left()) * sx)) - 1, int(std::ceil((on.bottom() - shown.top()) * sy)) - 1))
                                   .intersected(source.rect());
            if (area.width() < 2 || area.height() < 2)
                break;
            // The same look at any size: a fortieth of the frame's short edge, in the source's
            // pixels. A line of text in a low picture, or large letters in any, need more: a third
            // of the area's own short side, and never less than 12 pixels of the photo (5-5).
            const QRectF box = QRectF(toTarget(item.points.at(0), target), toTarget(item.points.at(1), target)).normalized();
            const double step = qMax(qMax(shortEdge(size) / 40.0, shortEdge(box.size()) / 3.0) * qMin(sx, sy), 12.0 * qMax(photoPixel, 0.05));
            const QImage done = obscured(source, area, step, item.kind == PaneroMarkupItem::Kind::Pixelate);
            const QRectF to(shown.left() + area.left() / sx, shown.top() + area.top() / sy, area.width() / sx, area.height() / sy);
            painter.save();
            if (!qFuzzyIsNull(item.angle)) {
                QPainterPath clip;
                clip.addPolygon(covered);
                clip.closeSubpath();
                painter.setClipPath(clip, Qt::IntersectClip);
            }
            painter.drawImage(to, done);
            painter.restore();
            break;
        }
        case PaneroMarkupItem::Kind::Rectangle:
        case PaneroMarkupItem::Kind::Ellipse: {
            if (item.points.size() < 2)
                break;
            const QRectF box = QRectF(toTarget(item.points.at(0), target), toTarget(item.points.at(1), target)).normalized();
            painter.save();
            painter.translate(box.center());
            painter.rotate(item.angle);
            painter.translate(-box.center());
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            if (item.kind == PaneroMarkupItem::Kind::Rectangle)
                painter.drawRect(box);
            else
                painter.drawEllipse(box);
            painter.restore();
            break;
        }
        case PaneroMarkupItem::Kind::Arrow: {
            if (item.points.size() < 2)
                break;
            const QPointF tail = toTarget(item.points.at(0), target);
            const QPointF head = toTarget(item.points.at(1), target);
            const QPolygonF tip = arrowHead(tail, head, width);
            painter.setPen(pen);
            // the line stops inside the head, so its round end does not show
            const QPointF base = tip.size() == 3 ? (tip.at(1) + tip.at(2)) / 2 : head;
            painter.drawLine(tail, (base + head) / 2);
            painter.setPen(QPen(item.colour, 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.setBrush(item.colour);
            painter.drawPolygon(tip);
            break;
        }
        case PaneroMarkupItem::Kind::Highlight: {
            QColor colour = item.colour;
            colour.setAlphaF(0.4);
            pen.setColor(colour);
            pen.setCapStyle(Qt::FlatCap);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            QPolygonF stroke;
            for (const QPointF &point : item.points)
                stroke << toTarget(point, target);
            if (stroke.size() == 1)
                stroke << stroke.first() + QPointF(0.5, 0);
            painter.drawPolyline(stroke);
            break;
        }
        case PaneroMarkupItem::Kind::Text: {
            const QFont font = textFont(item, size);
            const QFontMetricsF metrics(font);
            const QPointF origin = toTarget(item.points.first(), target);
            QPainterPath path;
            const QStringList all = lines(item.text);
            for (int i = 0; i < all.size(); ++i)
                path.addText(origin + QPointF(0, metrics.ascent() + i * metrics.lineSpacing()), font, all.at(i));
            // a thin halo of the opposite brightness keeps it readable on any photo
            const QColor halo = qGray(item.colour.rgb()) > 128 ? QColor(0, 0, 0, 160) : QColor(255, 255, 255, 190);
            painter.setPen(QPen(halo, qMax(1.5, font.pixelSize() / 10.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(path);
            painter.setPen(Qt::NoPen);
            painter.setBrush(item.colour);
            painter.drawPath(path);
            break;
        }
        }
    }
    painter.restore();
}

void PaneroMarkupOps::apply(QImage &image, const PaneroMarkup &items)
{
    if (items.isEmpty() || image.isNull())
        return;
    // the areas take the photo's own pixels, not what other items drew over them
    const QImage source = image.copy();
    QPainter painter(&image);
    paint(painter, QRectF(image.rect()), items, source);
}

QString PaneroMarkupOps::toJson(const PaneroMarkup &items)
{
    QJsonArray array;
    for (const PaneroMarkupItem &item : items) {
        QJsonObject object;
        object.insert(QStringLiteral("k"), QString::fromLatin1(kindNames[int(item.kind)]));
        QJsonArray points;
        for (const QPointF &point : item.points)
            points.append(QJsonArray{point.x(), point.y()});
        object.insert(QStringLiteral("p"), points);
        object.insert(QStringLiteral("c"), item.colour.name(QColor::HexArgb));
        object.insert(QStringLiteral("w"), item.width);
        if (!item.text.isEmpty())
            object.insert(QStringLiteral("t"), item.text);
        if (!qFuzzyIsNull(item.angle))
            object.insert(QStringLiteral("a"), item.angle);
        array.append(object);
    }
    return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
}

PaneroMarkup PaneroMarkupOps::fromJson(const QString &json)
{
    PaneroMarkup items;
    const QJsonArray array = QJsonDocument::fromJson(json.toUtf8()).array();
    for (const QJsonValue &value : array) {
        const QJsonObject object = value.toObject();
        PaneroMarkupItem item;
        const QString kind = object.value(QStringLiteral("k")).toString();
        bool known = false;
        for (int i = 0; i < 7; ++i) {
            if (kind == QLatin1String(kindNames[i])) {
                item.kind = PaneroMarkupItem::Kind(i);
                known = true;
            }
        }
        if (!known)
            continue;
        const QJsonArray points = object.value(QStringLiteral("p")).toArray();
        for (const QJsonValue &point : points) {
            const QJsonArray xy = point.toArray();
            item.points.append(QPointF(xy.at(0).toDouble(), xy.at(1).toDouble()));
        }
        item.colour = QColor(object.value(QStringLiteral("c")).toString());
        item.width = qBound(1, object.value(QStringLiteral("w")).toInt(2), 3);
        item.text = object.value(QStringLiteral("t")).toString();
        item.angle = object.value(QStringLiteral("a")).toDouble();
        if (!item.points.isEmpty())
            items.append(item);
    }
    return items;
}

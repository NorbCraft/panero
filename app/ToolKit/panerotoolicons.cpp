/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotoolicons.h"

#include <QGuiApplication>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QStandardPaths>

namespace
{
bool darkWindows()
{
    return qGuiApp->palette().color(QPalette::Window).lightness() < 128;
}

/// Panero Line's light and dark drawing of one icon, chosen when painted.
class LineIconEngine : public QIconEngine
{
public:
    LineIconEngine(const QIcon &light, const QIcon &dark)
        : m_light(light)
        , m_dark(dark)
    {
    }
    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        current().paint(painter, rect, Qt::AlignCenter, mode, state);
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return current().pixmap(size, mode, state);
    }
    QSize actualSize(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return current().actualSize(size, mode, state);
    }
    QIconEngine *clone() const override
    {
        return new LineIconEngine(m_light, m_dark);
    }

private:
    const QIcon &current() const
    {
        return darkWindows() ? m_dark : m_light;
    }
    QIcon m_light;
    QIcon m_dark;
};

/// Mark, drawn in the window's colours when painted.
class MarkIconEngine : public QIconEngine
{
public:
    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        const QPalette palette = qGuiApp->palette();
        const QPalette::ColorGroup group = mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active;
        // The 24 px grid of Panero Line: a circle of radius 9, a stroke of 1.75.
        const qreal scale = qMin(rect.width(), rect.height()) / 24.0;
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->translate(rect.center() - QPointF(12 * scale, 12 * scale) + QPointF(0.5, 0.5));
        painter->scale(scale, scale);
        const bool on = state == QIcon::On;
        QPainterPath tick;
        tick.moveTo(8.2, 12.2);
        tick.lineTo(11, 15);
        tick.lineTo(16, 9.5);
        if (on) {
            painter->setPen(Qt::NoPen);
            QColor fill = PaneroToolIcons::markColor();
            if (mode == QIcon::Disabled)
                fill.setAlpha(110);
            painter->setBrush(fill);
            painter->drawEllipse(QPointF(12, 12), 10, 10);
            painter->setPen(QPen(Qt::white, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        } else {
            painter->setPen(QPen(palette.color(group, QPalette::WindowText), 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter->setBrush(Qt::NoBrush);
            painter->drawEllipse(QPointF(12, 12), 9, 9);
        }
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(tick);
        painter->restore();
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        const qreal ratio = qGuiApp->devicePixelRatio();
        QPixmap result(size * ratio);
        result.setDevicePixelRatio(ratio);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        return result;
    }
    QIconEngine *clone() const override
    {
        return new MarkIconEngine;
    }
};

QString linePath(const QString &variant, const QString &name)
{
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                  QStringLiteral("panero/icons/panero-line/") + variant + QLatin1Char('/') + name + QStringLiteral(".svg"));
}
}

QIcon PaneroToolIcons::icon(const QString &name)
{
    static QHash<QString, QIcon> cache;
    const auto cached = cache.constFind(name);
    if (cached != cache.constEnd())
        return *cached;
    const QString light = linePath(QStringLiteral("light"), name);
    const QString dark = linePath(QStringLiteral("dark"), name);
    const QIcon result = light.isEmpty() || dark.isEmpty() ? QIcon::fromTheme(name) : QIcon(new LineIconEngine(QIcon(light), QIcon(dark)));
    cache.insert(name, result);
    return result;
}

static std::function<QColor()> &markColorProvider()
{
    static std::function<QColor()> provider;
    return provider;
}

void PaneroToolIcons::setMarkColorProvider(const std::function<QColor()> &provider)
{
    markColorProvider() = provider;
}

QColor PaneroToolIcons::markColor()
{
    const QColor colour = markColorProvider() ? markColorProvider()() : QColor();
    return colour.isValid() ? colour : QColor(0xc6, 0x28, 0x28);
}

QIcon PaneroToolIcons::markIcon()
{
    return QIcon(new MarkIconEngine);
}

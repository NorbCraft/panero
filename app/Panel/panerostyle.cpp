/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerostyle.h"

#include "../ToolKit/panerocolours.h"

#include <QPainter>
#include <QStyleFactory>
#include <QStyleOption>
#include <QWidget>
#include <QWindow>

namespace
{
/// the edge of a field, over Fusion's own: that one is a shade of the window's colour, and
/// in the dark look a search field had none (10-16)
void drawFieldEdge(const QStyleOption *option, QPainter *painter)
{
    if (option->state & QStyle::State_HasFocus) // (drawn in the accent colour)
        return;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(option->palette.color(QPalette::Mid));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5), 2, 2);
    painter->restore();
}
}

PaneroStyle::PaneroStyle()
    : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion")))
{
    setObjectName(QStringLiteral("fusion")); // (what asks for the style's name means the look)
    setProperty("paneroStyle", true);
}

void PaneroStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    QProxyStyle::drawPrimitive(element, option, painter, widget);
    if (element == PE_FrameMenu) {
        // (Fusion takes a shade darker than the window: nothing to see in the dark look)
        painter->save();
        painter->setPen(option->palette.color(QPalette::Mid));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(option->rect.adjusted(0, 0, -1, -1));
        painter->restore();
        return;
    }
    if (element == PE_FrameLineEdit)
        drawFieldEdge(option, painter);
    if (element != PE_IndicatorCheckBox && element != PE_IndicatorRadioButton)
        return;
    QColor colour = PaneroColours::edge(option->palette);
    if (!(option->state & State_Enabled))
        colour.setAlphaF(0.45);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(colour, 1));
    painter->setBrush(Qt::NoBrush);
    // Fusion's own shapes, drawn over: a box with round corners, a disc
    if (element == PE_IndicatorCheckBox)
        painter->drawRoundedRect(QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5), 2, 2);
    else
        painter->drawEllipse(QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5));
    painter->restore();
}

void PaneroStyle::drawComplexControl(ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    QProxyStyle::drawComplexControl(control, option, painter, widget);
    const auto *spin = control == CC_SpinBox ? qstyleoption_cast<const QStyleOptionSpinBox *>(option) : nullptr;
    const auto *combo = control == CC_ComboBox ? qstyleoption_cast<const QStyleOptionComboBox *>(option) : nullptr;
    if ((spin && spin->frame) || (combo && combo->frame))
        drawFieldEdge(option, painter);
}

void PaneroStyle::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const auto *item = element == CE_MenuItem ? qstyleoption_cast<const QStyleOptionMenuItem *>(option) : nullptr;
    if (item && !item->icon.isNull() && (item->state & State_Selected) && (item->state & State_Enabled)) {
        QStyleOptionMenuItem marked = *item;
        const int size = pixelMetric(PM_SmallIconSize, option, widget);
        marked.icon = QIcon(PaneroColours::inked(item->icon.pixmap(widget ? widget->window()->windowHandle() : nullptr, QSize(size, size)),
                                                 option->palette.color(QPalette::HighlightedText)));
        QProxyStyle::drawControl(element, &marked, painter, widget);
        return;
    }
    const auto *button = element == CE_PushButtonBevel ? qstyleoption_cast<const QStyleOptionButton *>(option) : nullptr;
    if (!button || (button->features & (QStyleOptionButton::Flat | QStyleOptionButton::HasMenu))) {
        QProxyStyle::drawControl(element, option, painter, widget);
        return;
    }
    const QPalette &colours = option->palette;
    const bool enabled = option->state & State_Enabled;
    const bool down = option->state & (State_Sunken | State_On);
    const bool marked = enabled && (option->state & (State_MouseOver | State_On | State_HasFocus));
    const qreal width = enabled && (option->state & (State_On | State_HasFocus)) ? 2 : 1;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(colours.color(marked ? QPalette::Highlight : enabled ? QPalette::Mid : QPalette::Midlight), width));
    painter->setBrush(colours.color(down ? QPalette::Midlight : QPalette::Button));
    const QRectF box = QRectF(option->rect).adjusted(width / 2, width / 2, -width / 2, -width / 2);
    const qreal radius = qMin<qreal>(7, box.height() / 4);
    painter->drawRoundedRect(box, radius, radius);
    painter->restore();
}

QSize PaneroStyle::sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &contents, const QWidget *widget) const
{
    QSize size = QProxyStyle::sizeFromContents(type, option, contents, widget);
    const auto *button = type == CT_PushButton ? qstyleoption_cast<const QStyleOptionButton *>(option) : nullptr;
    if (button && !button->text.isEmpty() && !(button->features & QStyleOptionButton::Flat))
        size = size.expandedTo(QSize(contents.width() + 28, contents.height() + 12)); // the pop-ups' padding
    return size;
}

QPixmap PaneroStyle::generatedIconPixmap(QIcon::Mode mode, const QPixmap &pixmap, const QStyleOption *option) const
{
    if (mode == QIcon::Selected)
        return PaneroColours::inked(pixmap, option->palette.color(QPalette::HighlightedText));
    return QProxyStyle::generatedIconPixmap(mode, pixmap, option);
}

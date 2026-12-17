/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotooltiles.h"

#include <QFontMetrics>
#include <QIcon>
#include <QPainter>

PaneroToolTile::PaneroToolTile(const QIcon &icon, const QString &text, QWidget *parent)
    : QToolButton(parent)
{
    setIcon(icon);
    setText(text);
    setToolTip(text);
    setCheckable(true);
    setAutoRaise(true);
    setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

QSize PaneroToolTile::sizeHint() const
{
    const QFontMetrics metrics = fontMetrics();
    return QSize(qMax(56, metrics.horizontalAdvance(text()) + 10), 22 + metrics.height() + 16);
}

void PaneroToolTile::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(1, 1, -1, -1);
    QColor ink = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
    if (isChecked()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(palette().color(QPalette::Highlight));
        painter.drawRoundedRect(box, 6, 6);
        ink = palette().color(QPalette::HighlightedText);
    } else {
        QColor fill = ink;
        fill.setAlpha(isDown() ? 50 : underMouse() ? 25 : 0);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(box, 6, 6);
    }
    if (hasFocus()) {
        painter.setPen(QPen(palette().color(QPalette::Highlight), 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(box, 6, 6);
    }
    // the line icon in the text's colour, so it reads on the accent too
    QPixmap pixmap = icon().pixmap(QSize(22, 22), isEnabled() ? QIcon::Normal : QIcon::Disabled);
    QImage tinted = pixmap.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter tint(&tinted);
        tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tint.fillRect(tinted.rect(), ink);
    }
    const QSizeF iconSize = QSizeF(tinted.size()) / qMax(1.0, qreal(tinted.devicePixelRatio()));
    painter.drawImage(QRectF(QPointF((width() - iconSize.width()) / 2, 7), iconSize), tinted);
    painter.setPen(ink);
    const QRect label(2, 7 + 22 + 3, width() - 4, height() - 7 - 22 - 3);
    painter.drawText(label, Qt::AlignHCenter | Qt::AlignTop | Qt::TextHideMnemonic,
                     fontMetrics().elidedText(text(), Qt::ElideRight, label.width()));
}

PaneroSwatch::PaneroSwatch(const QColor &colour, const QString &name, QWidget *parent)
    : QToolButton(parent)
    , m_colour(colour)
{
    setToolTip(name);
    setAccessibleName(name);
    setCheckable(true);
    setAutoRaise(true);
}

QSize PaneroSwatch::sizeHint() const
{
    return QSize(30, 30);
}

void PaneroSwatch::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
    const QColor ink = palette().color(QPalette::WindowText);
    if (isChecked() || hasFocus()) {
        painter.setPen(QPen(palette().color(QPalette::Highlight), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(box);
    } else if (underMouse()) {
        QColor ring = ink;
        ring.setAlpha(60);
        painter.setPen(QPen(ring, 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(box);
    }
    // a thin edge so white and black show on any theme
    QColor edge = ink;
    edge.setAlpha(90);
    painter.setPen(QPen(edge, 1));
    painter.setBrush(m_colour);
    painter.drawEllipse(box.adjusted(4, 4, -4, -4));
}

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSTYLE_H
#define PANEROSTYLE_H

#include <QProxyStyle>

/**
 * Qt's Fusion as Panero uses it. Fusion takes the edge of a check box or a radio button from
 * the window's colour, a little darker: in the dark look an empty box could not be seen
 * (review 10-1). Its buttons are nearly square; the pop-ups and the windows have round ones
 * from their style sheets, and the buttons beside them look the same from here (10-16).
 */
class PaneroStyle : public QProxyStyle
{
public:
    PaneroStyle();
    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget = nullptr) const override;
    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget = nullptr) const override;
    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget = nullptr) const override;
    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &contents, const QWidget *widget = nullptr) const override;
    /// a line icon on a selected row has the colour of the row's text
    QPixmap generatedIconPixmap(QIcon::Mode mode, const QPixmap &pixmap, const QStyleOption *option) const override;
};

#endif // PANEROSTYLE_H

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
 * (review 10-1).
 */
class PaneroStyle : public QProxyStyle
{
public:
    PaneroStyle();
    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget = nullptr) const override;
};

#endif // PANEROSTYLE_H

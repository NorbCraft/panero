/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTOOLTILES_H
#define PANEROTOOLTILES_H

#include <QColor>
#include <QToolButton>

// The choosers of a drawing tool's panel (tool kit, TOOLS-SPEC §1.2): Markup
// in Photos' Edit (PH-5) and the notes of Fill & Sign in Panero PDF (DOC-7).

/// A tool of Markup (PH-5): its icon above its name, checkable; the
/// chosen one in the accent colour like the chips.
class PaneroToolTile : public QToolButton
{
public:
    PaneroToolTile(const QIcon &icon, const QString &text, QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
};

/// A colour to choose (Markup): a round, checkable swatch.
class PaneroSwatch : public QToolButton
{
public:
    PaneroSwatch(const QColor &colour, const QString &name, QWidget *parent = nullptr);
    QColor colour() const
    {
        return m_colour;
    }
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QColor m_colour;
};

#endif // PANEROTOOLTILES_H

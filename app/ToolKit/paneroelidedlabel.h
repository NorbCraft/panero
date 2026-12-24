/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROELIDEDLABEL_H
#define PANEROELIDEDLABEL_H

#include <QLabel>
#include <QPainter>
#include <QStyle>

/// A label that shortens its text with "…" when it has too little room, instead of being cut
/// or making its window wider.
class PaneroElidedLabel : public QLabel
{
public:
    explicit PaneroElidedLabel(QWidget *parent = nullptr, Qt::TextElideMode mode = Qt::ElideRight)
        : QLabel(parent)
        , m_mode(mode)
    {
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        const QRect box = contentsRect();
        const QString shown = fontMetrics().elidedText(text(), m_mode, box.width());
        style()->drawItemText(&painter, box, int(alignment()), palette(), isEnabled(), shown, foregroundRole());
    }

private:
    const Qt::TextElideMode m_mode;
};

#endif // PANEROELIDEDLABEL_H

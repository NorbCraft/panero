/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMARKUPLAYER_H
#define PANEROMARKUPLAYER_H

#include "paneromarkup.h"

#include <QPointer>
#include <QWidget>

class QLineEdit;
class PaneroImageCanvas;

/**
 * Edit's Markup tool on the photo (PH-5): a transparent layer over the
 * canvas's viewport that draws the markup live and turns drags into
 * arrows, shapes, highlighter strokes and areas; a click places text, and
 * with Select an item is picked, moved, restyled or removed (Delete). Only
 * finished changes leave it (edited), each one an undo step of the edit.
 * The edit preview under it is rendered without the markup.
 */
class PaneroMarkupLayer : public QWidget
{
    Q_OBJECT

public:
    /// The tools: Select, then one per PaneroMarkupItem::Kind.
    enum { Select = -1 };

    explicit PaneroMarkupLayer(PaneroImageCanvas *canvas);
    /// Shows the layer over the photo, or hides it and ends any typing.
    void setActive(bool active);
    bool isActive() const { return m_active; }
    /// The edit's markup; the selected item stays selected while it exists.
    void setItems(const PaneroMarkup &items);
    /// Where the photo's units lie on the canvas's image, in its logical
    /// pixels (PaneroImageOps::markupFrame).
    void setFrame(const QRectF &frame);
    void setTool(int tool);
    /// The colour and size of new items, and of the selected one.
    void setStyle(const QColor &colour, int width);
    int selected() const { return m_selected; }
    /// Ends typing, keeping the text (before a save).
    void finishTyping();

Q_SIGNALS:
    /// A finished change: the whole markup after it.
    void edited(const PaneroMarkup &items);
    /// An item was selected: its colour and size, for the panel.
    void styleShown(const QColor &colour, int width);

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QRectF screenFrame() const; ///< the photo's units on the layer
    QPointF toUnit(const QPointF &position) const;
    QPointF toScreen(const QPointF &unit) const;
    void select(int index);
    void commit(const PaneroMarkup &items);
    void startText(const QPointF &unit, int index);
    void finishText(bool keep);
    void updateCursor(const QPointF &position);
    void trace() const;

    QPointer<PaneroImageCanvas> m_canvas;
    bool m_active = false;
    PaneroMarkup m_items;
    QRectF m_frame;
    int m_tool = int(PaneroMarkupItem::Kind::Arrow);
    QColor m_colour = QColor(230, 40, 40);
    int m_width = 2;
    int m_selected = -1;
    // a drag: a new item, a moved one or the photo panned
    enum class Drag { None, Draw, Move, Pan };
    Drag m_drag = Drag::None;
    PaneroMarkupItem m_drawing;
    QPointF m_pressUnit;
    QPoint m_pressPosition;
    QPoint m_pressScroll;
    PaneroMarkupItem m_moveStart;
    // text being typed: where, and the item it replaces (-1: a new one)
    QLineEdit *m_text = nullptr;
    QPointF m_textUnit;
    int m_textIndex = -1;
};

#endif // PANEROMARKUPLAYER_H

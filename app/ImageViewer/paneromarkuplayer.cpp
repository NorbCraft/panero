/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneromarkuplayer.h"
#include "paneroimagecanvas.h"

#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QScrollBar>

namespace
{
const char *const kindNames[] = {"arrow", "rectangle", "ellipse", "text", "highlight", "blur", "pixelate"};

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}
}

PaneroMarkupLayer::PaneroMarkupLayer(PaneroImageCanvas *canvas)
    : QWidget(canvas->viewport())
    , m_canvas(canvas)
{
    setObjectName(QStringLiteral("markupLayer"));
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(QStringLiteral("Markup"));
    canvas->viewport()->installEventFilter(this);
    // the photo moves under the layer when it is scrolled or zoomed
    connect(canvas, &PaneroImageCanvas::zoomChanged, this, QOverload<>::of(&QWidget::update));
    connect(canvas->horizontalScrollBar(), &QScrollBar::valueChanged, this, QOverload<>::of(&QWidget::update));
    connect(canvas->verticalScrollBar(), &QScrollBar::valueChanged, this, QOverload<>::of(&QWidget::update));
    setGeometry(canvas->viewport()->rect());
    hide();
}

void PaneroMarkupLayer::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    if (!active) {
        finishText(true);
        m_drag = Drag::None;
        m_selected = -1;
        hide();
        return;
    }
    setGeometry(m_canvas->viewport()->rect());
    show();
    raise();
    setFocus(Qt::OtherFocusReason);
    trace();
}

void PaneroMarkupLayer::setItems(const PaneroMarkup &items)
{
    if (m_drag != Drag::None)
        return; // the drag's own state wins until it ends
    if (tracing() && items != m_items)
        qInfo("ui: markup shown items=%d", int(items.size()));
    m_items = items;
    if (m_selected >= m_items.size())
        m_selected = -1;
    update();
}

void PaneroMarkupLayer::setFrame(const QRectF &frame)
{
    if (frame == m_frame)
        return;
    m_frame = frame;
    update();
    if (m_active)
        trace();
}

void PaneroMarkupLayer::setTool(int tool)
{
    finishText(true);
    if (tool == m_tool)
        return;
    m_tool = tool;
    // drawing tools draw; only Select keeps a selection
    if (tool != Select)
        select(-1);
    updateCursor(mapFromGlobal(QCursor::pos()));
    if (tracing())
        qInfo("ui: markup tool %s", tool == Select ? "select" : kindNames[qBound(0, tool, 6)]);
}

void PaneroMarkupLayer::setStyle(const QColor &colour, int width)
{
    m_colour = colour;
    m_width = qBound(1, width, 3);
    if (m_text && m_text->isVisible()) {
        PaneroMarkupItem probe;
        probe.width = m_width;
        QFont font = m_text->font();
        font.setPixelSize(qMax(8, qRound(PaneroMarkupOps::textSize(probe, screenFrame().size()))));
        m_text->setFont(font);
        QPalette palette = m_text->palette();
        palette.setColor(QPalette::Text, m_colour);
        m_text->setPalette(palette);
        m_text->adjustSize();
    }
    if (m_selected < 0 || m_selected >= m_items.size())
        return;
    const PaneroMarkupItem &item = m_items.at(m_selected);
    if (item.colour == m_colour && item.width == m_width)
        return;
    PaneroMarkup items = m_items;
    items[m_selected].colour = m_colour;
    items[m_selected].width = m_width;
    commit(items);
}

void PaneroMarkupLayer::finishTyping()
{
    finishText(true);
}

QRectF PaneroMarkupLayer::screenFrame() const
{
    const QRectF photo = m_canvas ? m_canvas->photoRect() : QRectF();
    const QSize logical = m_canvas ? m_canvas->logicalSize() : QSize();
    if (photo.isEmpty() || logical.isEmpty() || m_frame.isEmpty())
        return {};
    const double x = photo.width() / logical.width();
    const double y = photo.height() / logical.height();
    return QRectF(photo.left() + m_frame.left() * x, photo.top() + m_frame.top() * y, m_frame.width() * x, m_frame.height() * y);
}

QPointF PaneroMarkupLayer::toUnit(const QPointF &position) const
{
    const QRectF frame = screenFrame();
    if (frame.isEmpty())
        return {};
    return QPointF((position.x() - frame.left()) / frame.width(), (position.y() - frame.top()) / frame.height());
}

QPointF PaneroMarkupLayer::toScreen(const QPointF &unit) const
{
    const QRectF frame = screenFrame();
    return QPointF(frame.left() + unit.x() * frame.width(), frame.top() + unit.y() * frame.height());
}

void PaneroMarkupLayer::select(int index)
{
    if (index == m_selected)
        return;
    m_selected = index;
    if (index >= 0 && index < m_items.size())
        Q_EMIT styleShown(m_items.at(index).colour, m_items.at(index).width);
    update();
}

void PaneroMarkupLayer::commit(const PaneroMarkup &items)
{
    m_items = items;
    if (m_selected >= m_items.size())
        m_selected = -1;
    update();
    if (tracing()) {
        QStringList kinds;
        for (const PaneroMarkupItem &item : items)
            kinds << QString::fromLatin1(kindNames[int(item.kind)]);
        qInfo("ui: markup items=%d kinds=%s", int(items.size()), qPrintable(kinds.join(QLatin1Char(','))));
    }
    Q_EMIT edited(items);
}

void PaneroMarkupLayer::trace() const
{
    if (!tracing() || !m_canvas)
        return;
    const QRectF frame = screenFrame();
    const QRect photo = m_canvas->photoRect().toAlignedRect().intersected(rect());
    const QPoint at = mapToGlobal(photo.topLeft());
    qInfo("ui: markup photo=%d,%d %dx%d frame=%d,%d %dx%d", at.x(), at.y(), photo.width(), photo.height(),
          mapToGlobal(frame.topLeft().toPoint()).x(), mapToGlobal(frame.topLeft().toPoint()).y(), qRound(frame.width()), qRound(frame.height()));
}

bool PaneroMarkupLayer::event(QEvent *event)
{
    // Delete, Backspace and Esc act on the selection here, not on the
    // window's shortcuts (the Trash, the previous photo, leaving Edit)
    if (event->type() == QEvent::ShortcutOverride) {
        const auto *key = static_cast<QKeyEvent *>(event);
        const bool typing = m_text && m_text->isVisible();
        const bool selection = m_selected >= 0 && key->modifiers() == Qt::NoModifier;
        if ((selection && (key->key() == Qt::Key_Delete || key->key() == Qt::Key_Backspace || key->key() == Qt::Key_Escape))
            || (typing && key->key() == Qt::Key_Escape)) {
            event->accept();
            return true;
        }
    }
    return QWidget::event(event);
}

bool PaneroMarkupLayer::eventFilter(QObject *watched, QEvent *event)
{
    if (m_canvas && watched == m_canvas->viewport() && event->type() == QEvent::Resize) {
        setGeometry(m_canvas->viewport()->rect());
        if (m_active)
            trace();
    }
    return QWidget::eventFilter(watched, event);
}

void PaneroMarkupLayer::paintEvent(QPaintEvent *)
{
    const QRectF frame = screenFrame();
    if (!m_active || frame.isEmpty() || !m_canvas)
        return;
    const QRectF photo = m_canvas->photoRect();
    QPainter painter(this);
    painter.setClipRect(photo.intersected(QRectF(rect())));
    PaneroMarkup items = m_items;
    if (m_drag == Drag::Draw)
        items.append(m_drawing);
    // the text being typed shows in its field
    if (m_text && m_text->isVisible() && m_textIndex >= 0 && m_textIndex < items.size())
        items.remove(m_textIndex);
    const double photoPixel = m_canvas->image().width() / qMax(1.0, double(m_canvas->logicalSize().width()));
    PaneroMarkupOps::paint(painter, frame, items, m_canvas->image(), photo, photoPixel);
    if (m_selected < 0 || m_selected >= m_items.size() || (m_text && m_text->isVisible()))
        return;
    // the selection: a dashed box in the accent colour on a white one
    const PaneroMarkupItem &item = m_items.at(m_selected);
    const QRectF box = PaneroMarkupOps::bounds(item, frame.size());
    const double margin = PaneroMarkupOps::lineWidth(item, frame.size()) / 2 + 5;
    const QRectF on = QRectF(toScreen(box.topLeft()), toScreen(box.bottomRight())).adjusted(-margin, -margin, margin, margin);
    painter.setClipping(false);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(255, 255, 255, 220), 3));
    painter.drawRoundedRect(on, 4, 4);
    QPen dashed(palette().color(QPalette::Highlight), 1.5, Qt::DashLine);
    painter.setPen(dashed);
    painter.drawRoundedRect(on, 4, 4);
}

void PaneroMarkupLayer::mousePressEvent(QMouseEvent *event)
{
    setFocus(Qt::MouseFocusReason);
    if (event->button() != Qt::LeftButton || screenFrame().isEmpty()) {
        QWidget::mousePressEvent(event);
        return;
    }
    if (m_text && m_text->isVisible()) {
        // a click beside the text ends it
        finishText(true);
        return;
    }
    const QPointF unit = toUnit(event->localPos());
    const QSizeF size = screenFrame().size();
    m_pressUnit = unit;
    m_pressPosition = event->pos();
    if (m_tool == Select) {
        const int hit = PaneroMarkupOps::itemAt(m_items, unit, size);
        select(hit);
        if (hit >= 0) {
            m_drag = Drag::Move;
            m_moveStart = m_items.at(hit);
        } else {
            // beside the items a zoomed photo is moved
            m_drag = Drag::Pan;
            m_pressScroll = QPoint(m_canvas->horizontalScrollBar()->value(), m_canvas->verticalScrollBar()->value());
            setCursor(Qt::ClosedHandCursor);
        }
        return;
    }
    if (m_tool == int(PaneroMarkupItem::Kind::Text)) {
        // on a text: change it; elsewhere: a new one
        const int hit = PaneroMarkupOps::itemAt(m_items, unit, size);
        if (hit >= 0 && m_items.at(hit).kind == PaneroMarkupItem::Kind::Text)
            startText(m_items.at(hit).points.first(), hit);
        else
            startText(unit, -1);
        return;
    }
    m_drag = Drag::Draw;
    m_drawing = PaneroMarkupItem();
    m_drawing.kind = PaneroMarkupItem::Kind(qBound(0, m_tool, 6));
    m_drawing.colour = m_colour;
    m_drawing.width = m_width;
    m_drawing.points = {unit};
    if (m_drawing.kind != PaneroMarkupItem::Kind::Highlight)
        m_drawing.points.append(unit);
    update();
}

void PaneroMarkupLayer::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF unit = toUnit(event->localPos());
    switch (m_drag) {
    case Drag::None:
        updateCursor(event->localPos());
        return;
    case Drag::Draw:
        if (m_drawing.kind == PaneroMarkupItem::Kind::Highlight) {
            if (QLineF(toScreen(m_drawing.points.last()), event->localPos()).length() >= 2)
                m_drawing.points.append(unit);
        } else {
            m_drawing.points[1] = unit;
        }
        break;
    case Drag::Move:
        if (m_selected >= 0 && m_selected < m_items.size())
            m_items[m_selected] = PaneroMarkupOps::moved(m_moveStart, unit - m_pressUnit);
        break;
    case Drag::Pan: {
        const QPoint moved = event->pos() - m_pressPosition;
        m_canvas->horizontalScrollBar()->setValue(m_pressScroll.x() - moved.x());
        m_canvas->verticalScrollBar()->setValue(m_pressScroll.y() - moved.y());
        break;
    }
    }
    update();
}

void PaneroMarkupLayer::mouseReleaseEvent(QMouseEvent *event)
{
    const Drag drag = m_drag;
    m_drag = Drag::None;
    if (drag == Drag::Draw) {
        // a click without a drag draws nothing
        const QRectF box = PaneroMarkupOps::bounds(m_drawing, screenFrame().size());
        const QRectF on(toScreen(box.topLeft()), toScreen(box.bottomRight()));
        if (qMax(on.width(), on.height()) >= 4) {
            PaneroMarkup items = m_items;
            items.append(m_drawing);
            m_selected = -1;
            commit(items);
        }
        update();
    } else if (drag == Drag::Move) {
        if (m_selected >= 0 && m_selected < m_items.size() && m_items.at(m_selected) != m_moveStart)
            commit(m_items);
    }
    updateCursor(event->localPos());
}

void PaneroMarkupLayer::mouseDoubleClickEvent(QMouseEvent *event)
{
    // a double-click on a text changes it, whatever the tool
    const int hit = PaneroMarkupOps::itemAt(m_items, toUnit(event->localPos()), screenFrame().size());
    if (event->button() == Qt::LeftButton && hit >= 0 && m_items.at(hit).kind == PaneroMarkupItem::Kind::Text) {
        m_drag = Drag::None;
        startText(m_items.at(hit).points.first(), hit);
        return;
    }
    mousePressEvent(event);
}

void PaneroMarkupLayer::keyPressEvent(QKeyEvent *event)
{
    if (m_text && m_text->isVisible() && event->key() == Qt::Key_Escape) {
        finishText(false);
        return;
    }
    if (m_selected >= 0 && m_selected < m_items.size() && event->modifiers() == Qt::NoModifier) {
        if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
            PaneroMarkup items = m_items;
            items.remove(m_selected);
            m_selected = -1;
            commit(items);
            return;
        }
        if (event->key() == Qt::Key_Escape) {
            select(-1);
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

void PaneroMarkupLayer::startText(const QPointF &unit, int index)
{
    if (!m_text) {
        m_text = new QLineEdit(this);
        m_text->setObjectName(QStringLiteral("markupText"));
        m_text->setFrame(false);
        m_text->setAttribute(Qt::WA_TranslucentBackground);
        m_text->setStyleSheet(QStringLiteral("QLineEdit { background: rgba(0, 0, 0, 60); border: 1px dashed palette(highlight);"
                                             " border-radius: 3px; padding: 0px 2px; }"));
        connect(m_text, &QLineEdit::returnPressed, this, [this]() { finishText(true); });
        connect(m_text, &QLineEdit::editingFinished, this, [this]() { finishText(true); });
        connect(m_text, &QLineEdit::textChanged, this, [this]() {
            const QFontMetrics metrics(m_text->font());
            m_text->resize(qMax(metrics.horizontalAdvance(QStringLiteral("M")) * 6, metrics.horizontalAdvance(m_text->text()) + 16),
                           m_text->height());
        });
    }
    m_textUnit = unit;
    m_textIndex = index;
    const PaneroMarkupItem *existing = index >= 0 && index < m_items.size() ? &m_items.at(index) : nullptr;
    if (existing) {
        m_colour = existing->colour;
        m_width = existing->width;
        m_selected = index;
        Q_EMIT styleShown(m_colour, m_width);
    }
    PaneroMarkupItem probe;
    probe.width = m_width;
    QFont font = m_text->font();
    font.setBold(true);
    font.setPixelSize(qMax(8, qRound(PaneroMarkupOps::textSize(probe, screenFrame().size()))));
    m_text->setFont(font);
    QPalette palette = m_text->palette();
    palette.setColor(QPalette::Text, m_colour);
    m_text->setPalette(palette);
    m_text->setText(existing ? existing->text : QString());
    const QFontMetrics metrics(font);
    m_text->resize(qMax(metrics.horizontalAdvance(QStringLiteral("M")) * 6, metrics.horizontalAdvance(m_text->text()) + 16),
                   metrics.height() + 6);
    // the field's text starts where the item's does
    m_text->move((toScreen(unit) - QPointF(3, 3)).toPoint());
    m_text->show();
    m_text->setFocus(Qt::OtherFocusReason);
    m_text->selectAll();
    update();
    if (tracing()) {
        const QPoint at = m_text->mapToGlobal(QPoint(m_text->width() / 2, m_text->height() / 2));
        qInfo("ui: markup typing at=%d,%d %s", at.x(), at.y(), existing ? "change" : "new");
    }
}

void PaneroMarkupLayer::finishText(bool keep)
{
    if (!m_text || !m_text->isVisible())
        return;
    const QString text = m_text->text();
    // hiding the field takes its focus, which finishes it again: hidden first
    m_text->hide();
    setFocus(Qt::OtherFocusReason);
    const int index = m_textIndex;
    m_textIndex = -1;
    update();
    if (!keep)
        return;
    PaneroMarkup items = m_items;
    if (index >= 0 && index < items.size()) {
        if (text.trimmed().isEmpty()) {
            items.remove(index);
            m_selected = -1;
        } else if (items.at(index).text != text || items.at(index).colour != m_colour || items.at(index).width != m_width) {
            items[index].text = text;
            items[index].colour = m_colour;
            items[index].width = m_width;
        } else {
            return;
        }
    } else {
        if (text.trimmed().isEmpty())
            return;
        PaneroMarkupItem item;
        item.kind = PaneroMarkupItem::Kind::Text;
        item.points = {m_textUnit};
        item.colour = m_colour;
        item.width = m_width;
        item.text = text;
        items.append(item);
    }
    commit(items);
}

void PaneroMarkupLayer::updateCursor(const QPointF &position)
{
    if (!m_active)
        return;
    if (m_tool == int(PaneroMarkupItem::Kind::Text)) {
        setCursor(Qt::IBeamCursor);
    } else if (m_tool != Select) {
        setCursor(Qt::CrossCursor);
    } else if (PaneroMarkupOps::itemAt(m_items, toUnit(position), screenFrame().size()) >= 0) {
        setCursor(Qt::SizeAllCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }
}

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroresizeband.h"
#include "../compat/paneroqtcompat.h"

#include <QApplication>
#include <QMouseEvent>
#include <QScrollBar>
#include <QWindow>

#include <cstdio>

namespace
{
constexpr int bandWidth = 8;
constexpr int scrollBarBand = 3;
constexpr int cornerLength = 22;

Qt::CursorShape cursorFor(Qt::Edges edges)
{
    if (edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge))
        return Qt::SizeFDiagCursor;
    if (edges == (Qt::RightEdge | Qt::TopEdge) || edges == (Qt::LeftEdge | Qt::BottomEdge))
        return Qt::SizeBDiagCursor;
    if (edges & (Qt::LeftEdge | Qt::RightEdge))
        return Qt::SizeHorCursor;
    return Qt::SizeVerCursor;
}

/// A normal, resizable window that is neither maximised nor full screen.
bool resizable(const QWindow *window)
{
    const Qt::WindowType type = window->type();
    if (type != Qt::Window && type != Qt::Dialog)
        return false;
    if (window->flags() & Qt::FramelessWindowHint)
        return false;
    if (window->windowStates() & (Qt::WindowMaximized | Qt::WindowFullScreen | Qt::WindowMinimized))
        return false;
    return window->minimumSize() != window->maximumSize();
}
}

PaneroResizeBand::PaneroResizeBand(QObject *parent)
    : QObject(parent)
{
}

void PaneroResizeBand::install()
{
    const bool forced = qEnvironmentVariableIntValue("PANERO_RESIZE_BAND") == 1;
    const bool gnomeWayland = QGuiApplication::platformName().startsWith(QLatin1String("wayland"))
        && qgetenv("QT_WAYLAND_DECORATION") == "gnome";
    if (!forced && !gnomeWayland)
        return;
    qApp->installEventFilter(new PaneroResizeBand(qApp));
}

int PaneroResizeBand::edgesAt(double x, double y, int width, int height, int band)
{
    if (x < 0 || y < 0 || x >= width || y >= height)
        return 0;
    const bool left = x < band;
    const bool right = x >= width - band;
    const bool bottom = y >= height - band;
    Qt::Edges edges;
    if (left || right) {
        edges |= left ? Qt::LeftEdge : Qt::RightEdge;
        // Near a corner the side band resizes both ways.
        if (y >= height - cornerLength)
            edges |= Qt::BottomEdge;
        else if (y < cornerLength)
            edges |= Qt::TopEdge;
    } else if (bottom) {
        edges |= Qt::BottomEdge;
        if (x < cornerLength)
            edges |= Qt::LeftEdge;
        else if (x >= width - cornerLength)
            edges |= Qt::RightEdge;
    }
    return int(edges);
}

bool PaneroResizeBand::eventFilter(QObject *watched, QEvent *event)
{
    const QEvent::Type type = event->type();
    if (type != QEvent::MouseMove && type != QEvent::MouseButtonPress && type != QEvent::Leave)
        return false;
    // Only the events Qt hands to the windows themselves: every pointer
    // move arrives there, whether or not a widget tracks the mouse.
    auto *window = qobject_cast<QWindow *>(watched);
    if (!window)
        return false;
    if (type == QEvent::Leave) {
        setCursor(-1);
        return false;
    }
    const auto *mouse = static_cast<QMouseEvent *>(event);
    if (!resizable(window) || (type == QEvent::MouseMove && mouse->buttons() != Qt::NoButton)
        || (type == QEvent::MouseButtonPress && mouse->button() != Qt::LeftButton)) {
        setCursor(-1);
        return false;
    }
    const QPointF at = PaneroQt::position(mouse);
    Qt::Edges edges(edgesAt(at.x(), at.y(), window->width(), window->height(), bandWidth));
    if (edges) {
        // A scroll bar along the edge keeps most of its width.
        if (qobject_cast<QScrollBar *>(QApplication::widgetAt(PaneroQt::globalPosition(mouse).toPoint())))
            edges = Qt::Edges(edgesAt(at.x(), at.y(), window->width(), window->height(), scrollBarBand));
    }
    if (!edges) {
        setCursor(-1);
        return false;
    }
    if (type == QEvent::MouseMove) {
        setCursor(cursorFor(edges));
        return false;
    }
    const bool started = window->startSystemResize(edges);
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: resize band edges=%d started=%d\n", int(edges), int(started));
    if (!started)
        return false;
    setCursor(-1);
    return true;
}

void PaneroResizeBand::setCursor(int shape)
{
    if (shape == m_cursor)
        return;
    // Only the cursor this filter set is taken back.
    const QCursor *current = QGuiApplication::overrideCursor();
    if (m_cursor >= 0 && current && current->shape() == m_cursor) {
        if (shape >= 0)
            QGuiApplication::changeOverrideCursor(QCursor(Qt::CursorShape(shape)));
        else
            QGuiApplication::restoreOverrideCursor();
    } else if (shape >= 0) {
        QGuiApplication::setOverrideCursor(QCursor(Qt::CursorShape(shape)));
    }
    m_cursor = shape;
}

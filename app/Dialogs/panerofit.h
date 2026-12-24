/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFIT_H
#define PANEROFIT_H

#include "panerowindowstyle.h"

#include <QGuiApplication>
#include <QLayout>
#include <QList>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QWidget>

/**
 * Windows with many fields on a small screen (1024x600, or a large font): the fields
 * scroll, the buttons below them stay in sight. On a large enough screen nothing of it
 * is seen: the window opens as large as its content asks, without scroll bars.
 */
namespace PaneroFit
{
class ScrollPage : public QScrollArea
{
public:
    explicit ScrollPage(QWidget *page, QWidget *parent = nullptr)
        : QScrollArea(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setWidgetResizable(true);
        setFocusPolicy(Qt::NoFocus); // the fields have the keyboard, and the area follows them
        setWidget(page);
        page->setAutoFillBackground(false);
        viewport()->setAutoFillBackground(false);
    }

    QSize sizeHint() const override
    {
        // (a bar at the bottom would hide the last line and ask for one at the side)
        return widget()->sizeHint().expandedTo(widget()->minimumSizeHint()) + QSize(0, m_bar ? horizontalScrollBar()->sizeHint().height() : 0);
    }
    QSize minimumSizeHint() const override { return widget()->minimumSizeHint().boundedTo(QSize(300, 140)); }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QScrollArea::resizeEvent(event);
        const bool bar = width() < widget()->minimumSizeHint().width();
        if (bar != m_bar) {
            m_bar = bar;
            updateGeometry();
        }
    }
    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::LayoutRequest) // the page asks for another size
            updateGeometry();
        return QScrollArea::event(event);
    }

private:
    bool m_bar = false;
};

/// The size @p wanted, or what the screen of @p window has room for.
inline QSize onScreen(const QWidget *window, const QSize &wanted)
{
    const QScreen *screen = window->parentWidget() ? window->parentWidget()->window()->screen() : window->screen();
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    // the title bar and the borders are the window manager's
    return screen ? wanted.boundedTo(screen->availableGeometry().size() - QSize(16, 48)) : wanted;
}

/**
 * The size @p window asks for, before it is shown the first time. Styles are applied to
 * the fields only then, so its sizeHint() alone is too small (fields without their margins).
 */
inline QSize wanted(QWidget *window)
{
    QList<QWidget *> widgets = window->findChildren<QWidget *>();
    widgets.prepend(window);
    for (QWidget *widget : qAsConst(widgets))
        widget->ensurePolished();
    PaneroWindowStyle::apply(window); // (it would come with the first showing otherwise)
    // (from the inside to the outside: each layout asks its fields again)
    for (int i = widgets.count() - 1; i >= 0; --i) {
        if (QLayout *layout = widgets.at(i)->layout()) {
            layout->invalidate();
            layout->activate();
        }
        widgets.at(i)->updateGeometry();
    }
    return window->sizeHint();
}
} // namespace PaneroFit

#endif // PANEROFIT_H

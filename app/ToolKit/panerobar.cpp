/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerobar.h"
#include "panerotoolchrome.h"
#include "panerotoolicons.h"

#include <KLocalizedString>
#include <QAction>
#include <QCoreApplication>
#include <QEvent>
#include <QLayout>
#include <QMenu>
#include <QPainter>
#include <QTimer>
#include <QToolButton>

#include <algorithm>

PaneroBarLabel::PaneroBarLabel(QWidget *parent)
    : QLabel(parent)
{
    setTextFormat(Qt::PlainText);
}

QSize PaneroBarLabel::minimumSizeHint() const
{
    const QSize size = QLabel::minimumSizeHint();
    return QSize(qMin(size.width(), fontMetrics().averageCharWidth() * 6), size.height());
}

void PaneroBarLabel::paintEvent(QPaintEvent *event)
{
    if (contentsRect().width() >= fontMetrics().horizontalAdvance(text())) {
        QLabel::paintEvent(event);
        return;
    }
    QPainter painter(this);
    painter.setPen(palette().color(foregroundRole()));
    painter.drawText(contentsRect(), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
                     fontMetrics().elidedText(text(), Qt::ElideRight, contentsRect().width()));
}

struct PaneroBar::Item {
    QAction *action;
    QWidget *widget;
    bool space; // between groups or growing
    bool grows;
    bool goes; // can be in the menu
};

namespace
{
const char spaceProperty[] = "paneroSpace";

/// The width a layout would give @p widget at least, or (@p natural) its own.
int widthOf(QWidget *widget, bool natural)
{
    const QSizePolicy::Policy policy = widget->sizePolicy().horizontalPolicy();
    int width = widget->sizeHint().width();
    if (!natural) {
        if (policy == QSizePolicy::Ignored)
            width = 0;
        else if (policy & QSizePolicy::ShrinkFlag)
            width = widget->minimumSizeHint().width();
        else
            width = qMax(width, widget->minimumSizeHint().width());
    }
    return qMax(0, qMax(qMin(width, widget->maximumWidth()), widget->minimumWidth()));
}
}

PaneroBar::PaneroBar(const QString &title, QWidget *parent)
    : QToolBar(title, parent)
{
    setMovable(false);
    setFloatable(false);
    auto *more = new PaneroBarButton(this);
    m_more = more;
    more->setObjectName(QStringLiteral("barMoreButton"));
    more->setText(i18nc("@action:button the commands that have no room in the bar", "More"));
    more->setIcon(paneroUniformIcon(PaneroToolIcons::icon(QStringLiteral("panero-more"))));
    more->setToolTip(i18n("More commands"));
    more->setAccessibleName(i18n("More commands"));
    more->setPopupMode(QToolButton::InstantPopup);
    more->setNarrow(true); // the dots say it
    // no arrow below the dots
    more->setProperty("paneroNoArrow", true);
    auto *menu = new QMenu(more);
    more->setMenu(menu);
    connect(menu, &QMenu::aboutToShow, this, [this]() { fillMenu(); });
    more->hide();
}

void PaneroBar::keep(QWidget *widget)
{
    m_kept.insert(widget);
}

void PaneroBar::setOverflowOrder(const QStringList &names)
{
    m_order = names;
}

QStringList PaneroBar::overflowing() const
{
    QStringList names;
    for (QAction *action : actions()) {
        if (m_inMenu.contains(action))
            names << nameOf(action, widgetForAction(action));
    }
    return names;
}

QAction *PaneroBar::addSpace(bool grows, int width)
{
    auto *space = new QWidget(this);
    if (grows)
        space->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    else
        space->setFixedWidth(width);
    space->setProperty(spaceProperty, true);
    return addWidget(space);
}

bool PaneroBar::canGo(QWidget *widget) const
{
    if (!widget || m_kept.contains(widget))
        return false;
    if (dynamic_cast<PaneroZoomGroup *>(widget))
        return true;
    const auto *button = qobject_cast<QToolButton *>(widget);
    return button && (button->menu() || button->defaultAction());
}

QString PaneroBar::nameOf(QAction *action, QWidget *widget) const
{
    if (!action->objectName().isEmpty())
        return action->objectName();
    const auto *button = qobject_cast<QToolButton *>(widget);
    if (button && button->defaultAction())
        return KLocalizedString::removeAcceleratorMarker(button->defaultAction()->text());
    return widget ? widget->objectName() : QString();
}

QList<PaneroBar::Item> PaneroBar::items() const
{
    QList<Item> result;
    for (QAction *action : actions()) {
        QWidget *widget = widgetForAction(action);
        if (!widget || action == m_moreAction)
            continue;
        // hidden by the tool itself: the entry, or the command its button is for
        if (!action->isVisible() && !m_inMenu.contains(action) && !m_noGaps.contains(action) && !m_off.contains(action))
            continue;
        const QAction *command = commandOf(action);
        if (command && !command->isVisible())
            continue;
        const bool space = widget->property(spaceProperty).toBool();
        result << Item{action, widget, space, space && widget->maximumWidth() == QWIDGETSIZE_MAX, !space && canGo(widget)};
    }
    return result;
}

/// The command of a button that stands in the bar on its own; null for the rest.
QAction *PaneroBar::commandOf(QAction *action) const
{
    const auto *button = qobject_cast<QToolButton *>(widgetForAction(action));
    return button && button->defaultAction() != action ? button->defaultAction() : nullptr;
}

/// A command the tool hides takes its button along, and brings it back.
void PaneroBar::followCommands()
{
    m_off.clear();
    for (QAction *action : actions()) {
        QAction *command = commandOf(action);
        if (!command)
            continue;
        if (!command->isVisible())
            m_off.insert(action);
        if (m_followed.contains(command))
            continue;
        m_followed.insert(command);
        connect(command, &QObject::destroyed, this, [this, command]() { m_followed.remove(command); });
        connect(command, &QAction::changed, this, [this, command]() {
            for (QAction *entry : actions()) {
                if (commandOf(entry) == command && m_off.contains(entry) == command->isVisible())
                    QCoreApplication::postEvent(this, new QEvent(QEvent::LayoutRequest));
            }
        });
    }
}

/// The width the shown items need, without the gaps that have nothing on one side.
int PaneroBar::roomFor(const QList<Item> &items, const QSet<QAction *> &inMenu, bool narrow, bool natural) const
{
    int width = 0;
    int count = 0;
    int gap = -1;
    bool after = false; // a command stands before this one, with no growing space between
    const auto add = [&width, &count](int part) {
        width += part;
        ++count;
    };
    for (const Item &item : items) {
        if (inMenu.contains(item.action))
            continue;
        if (item.space && !item.grows) {
            gap = after ? item.widget->maximumWidth() : -1;
            continue;
        }
        if (item.grows) {
            add(0);
            after = false;
            gap = -1;
            continue;
        }
        if (gap >= 0)
            add(gap);
        gap = -1;
        after = true;
        const auto *fitting = dynamic_cast<PaneroBarItem *>(item.widget);
        add(fitting ? fitting->widthWhen(narrow && !m_kept.contains(item.widget)) : widthOf(item.widget, natural));
    }
    if (!inMenu.isEmpty())
        add(static_cast<PaneroBarButton *>(m_more)->widthWhen(true));
    return width + qMax(0, count - 1) * layout()->spacing();
}

QList<QAction *> PaneroBar::leavingOrder(const QList<Item> &items) const
{
    QList<QAction *> order;
    for (const QString &name : m_order) {
        for (const Item &item : items) {
            if (item.goes && !order.contains(item.action) && nameOf(item.action, item.widget) == name)
                order << item.action;
        }
    }
    for (int i = items.size() - 1; i >= 0; --i) {
        if (items.at(i).goes && !order.contains(items.at(i).action))
            order << items.at(i).action;
    }
    return order;
}

QSize PaneroBar::minimumSizeHint() const
{
    const QList<Item> all = items();
    QSet<QAction *> gone;
    for (const Item &item : all) {
        if (item.goes)
            gone.insert(item.action);
    }
    const QMargins own = contentsMargins(), inner = layout()->contentsMargins();
    return QSize(roomFor(all, gone, true, false) + own.left() + own.right() + inner.left() + inner.right(), QToolBar::minimumSizeHint().height());
}

/// "…" stands after the last command that can be in its menu.
void PaneroBar::placeMore()
{
    const QList<QAction *> shown = actions();
    int last = -1;
    for (int i = 0; i < shown.size(); ++i) {
        QWidget *widget = widgetForAction(shown.at(i));
        if (shown.at(i) != m_moreAction && canGo(widget))
            last = i;
    }
    if (last < 0)
        return;
    QAction *before = shown.value(last + 1); // null: at the end
    if (m_moreAction && before == m_moreAction)
        return;
    if (!m_moreAction) {
        m_moreAction = before ? insertWidget(before, m_more) : addWidget(m_more);
        m_moreAction->setVisible(false);
    } else {
        insertAction(before, m_moreAction);
    }
}

void PaneroBar::fit()
{
    if (m_fitting || !isVisible() || !layout())
        return;
    m_fitting = true;
    placeMore();
    const QList<Item> all = items(); // with those that are back
    followCommands();
    const QMargins inner = layout()->contentsMargins();
    const int room = contentsRect().width() - inner.left() - inner.right();
    QSet<QAction *> inMenu;
    const bool narrow = roomFor(all, inMenu, false, false) > room;
    if (narrow && m_moreAction) {
        const QList<QAction *> order = leavingOrder(all);
        for (QAction *action : order) {
            if (roomFor(all, inMenu, true, false) <= room)
                break;
            inMenu.insert(action);
        }
    }
    // gaps with a command on both sides only
    QSet<QAction *> noGaps;
    QAction *open = nullptr;
    bool after = false;
    for (const Item &item : all) {
        if (inMenu.contains(item.action))
            continue;
        if (item.space && !item.grows) {
            if (open || !after)
                noGaps.insert(item.action);
            else
                open = item.action;
        } else if (item.grows) {
            if (open)
                noGaps.insert(open);
            open = nullptr;
            after = false;
        } else {
            open = nullptr;
            after = true;
        }
    }
    if (open)
        noGaps.insert(open);

    const bool changed = inMenu != m_inMenu;
    m_inMenu = inMenu;
    m_noGaps = noGaps;
    bool moved = false;
    for (QAction *action : qAsConst(m_off)) {
        if (action->isVisible()) {
            action->setVisible(false);
            moved = true;
        }
    }
    for (const Item &item : all) {
        if (auto *fitting = dynamic_cast<PaneroBarItem *>(item.widget))
            moved = fitting->setNarrow(narrow && !m_kept.contains(item.widget)) || moved;
        const bool show = !inMenu.contains(item.action) && !noGaps.contains(item.action);
        if (item.action->isVisible() != show) {
            item.action->setVisible(show);
            moved = true;
        }
    }
    if (m_moreAction && m_moreAction->isVisible() == inMenu.isEmpty()) {
        m_moreAction->setVisible(!inMenu.isEmpty());
        moved = true;
    }
    if (moved)
        layout()->activate();
    m_fitting = false;
    if (changed && qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        QTimer::singleShot(0, this, [this]() {
            const QPoint at = m_more->mapToGlobal(m_more->rect().center());
            qInfo("ui: bar %s width=%d menu=%s more=%d,%d", qPrintable(objectName()), width(), qPrintable(overflowing().join(QLatin1Char(','))),
                  m_more->isVisible() ? at.x() : -1, m_more->isVisible() ? at.y() : -1);
        });
    }
}

void PaneroBar::fillMenu()
{
    QMenu *menu = m_more->menu();
    menu->clear();
    for (QObject *old : menu->findChildren<QMenu *>(QStringLiteral("barMoreZoom"), Qt::FindDirectChildrenOnly))
        old->deleteLater();
    bool gap = false;
    for (QAction *action : actions()) {
        QWidget *widget = widgetForAction(action);
        if (widget && widget->property(spaceProperty).toBool())
            gap = true;
        if (!m_inMenu.contains(action))
            continue;
        if (gap && !menu->isEmpty())
            menu->addSeparator();
        gap = false;
        if (auto *zoom = dynamic_cast<PaneroZoomGroup *>(widget)) {
            auto *levels = new QMenu(i18n("Zoom"), menu);
            levels->setObjectName(QStringLiteral("barMoreZoom"));
            levels->setIcon(PaneroToolIcons::icon(QStringLiteral("system-search")));
            zoom->fill(levels);
            menu->addMenu(levels);
            continue;
        }
        auto *button = qobject_cast<QToolButton *>(widget);
        if (!button)
            continue;
        if (QMenu *own = button->menu()) {
            // the button's own menu, as it fills itself when it opens
            const QAction *command = button->defaultAction();
            own->setTitle(command ? command->text().remove(QStringLiteral("…")) : button->accessibleName());
            own->setIcon(button->icon());
            menu->addMenu(own);
        } else {
            menu->addAction(button->defaultAction());
        }
    }
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        // where the entries are, for the window tests
        QTimer::singleShot(200, menu, [menu]() {
            QStringList places;
            for (QAction *entry : menu->actions()) {
                const QPoint at = menu->mapToGlobal(menu->actionGeometry(entry).center());
                if (!entry->isSeparator())
                    places << QStringLiteral("%1=%2,%3").arg(KLocalizedString::removeAcceleratorMarker(entry->text())).arg(at.x()).arg(at.y());
            }
            qInfo("ui: bar menu %s", qPrintable(places.join(QLatin1Char(';'))));
        });
    }
}

bool PaneroBar::event(QEvent *event)
{
    const bool result = QToolBar::event(event);
    switch (event->type()) {
    case QEvent::Resize:
    case QEvent::Show:
    case QEvent::LayoutRequest:
        fit();
        break;
    default:
        break;
    }
    return result;
}

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosortmenu.h"

#include "listpanel.h"
#include "PanelView/krview.h"
#include "PanelView/krviewitem.h"
#include "PanelView/krviewproperties.h"
#include "../icon.h"

#include <QActionGroup>
#include <QEvent>
#include <QMenu>

#include <KI18n/KLocalizedString>

namespace
{
struct Column {
    KrViewProperties::ColumnType type;
    QString text;
};

QList<Column> columns()
{
    return {{KrViewProperties::Name, i18nc("sort by", "Name")},
            {KrViewProperties::Ext, i18nc("sort by", "Extension")},
            {KrViewProperties::Size, i18nc("sort by", "Size")},
            {KrViewProperties::Modified, i18nc("sort by", "Modified")},
            {KrViewProperties::DateTaken, i18nc("sort by", "Date Taken")},
            {KrViewProperties::Rating, i18nc("sort by", "Rating")},
            {KrViewProperties::Type, i18nc("sort by", "Type")}};
}

void trace(const QString &line)
{
    static const bool enabled = qEnvironmentVariableIsSet("PANERO_UI_TRACE");
    if (enabled) {
        fprintf(stderr, "ui: %s\n", line.toLocal8Bit().constData());
        fflush(stderr);
    }
}

/// GUI tests: the new order and the first names in the view (PANERO_UI_TRACE)
void traceOrder(ListPanel *panel)
{
    if (!qEnvironmentVariableIsSet("PANERO_UI_TRACE") || !panel || !panel->view)
        return;
    QStringList names;
    for (KrViewItem *it = panel->view->getFirst(); it && names.size() < 6; it = panel->view->getNext(it))
        names << it->name();
    trace(QStringLiteral("sort=%1 first=%2").arg(PaneroSortMenu::describe(panel), names.join(QLatin1Char('|'))));
}
} // namespace

QString PaneroSortMenu::describe(ListPanel *panel)
{
    if (!panel || !panel->view)
        return QString();
    const KrViewProperties *props = panel->view->properties();
    QString column = i18nc("sort by", "Name");
    for (const Column &c : columns()) {
        if (c.type == props->sortColumn)
            column = c.text;
    }
    const bool descending = props->sortOptions & KrViewProperties::Descending;
    return descending ? i18nc("sort order: column", "%1, descending", column) : i18nc("sort order: column", "%1, ascending", column);
}

void PaneroSortMenu::fill(QMenu *menu, ListPanel *panel)
{
    if (!panel || !panel->view)
        return;
    QPointer<ListPanel> target(panel);
    const KrViewProperties *props = panel->view->properties();
    const bool descending = props->sortOptions & KrViewProperties::Descending;

    auto *columnGroup = new QActionGroup(menu);
    for (const Column &c : columns()) {
        QAction *a = menu->addAction(c.text);
        a->setCheckable(true);
        a->setChecked(props->sortColumn == c.type);
        columnGroup->addAction(a);
        const KrViewProperties::ColumnType type = c.type;
        QObject::connect(a, &QAction::triggered, menu, [target, type]() {
            if (!target || !target->view)
                return;
            const bool desc = target->view->properties()->sortOptions & KrViewProperties::Descending;
            target->view->setSortMode(type, desc);
            traceOrder(target);
        });
    }
    menu->addSeparator();
    auto *orderGroup = new QActionGroup(menu);
    const QPair<bool, QString> orders[] = {{false, i18nc("sort order", "Ascending")}, {true, i18nc("sort order", "Descending")}};
    for (const auto &o : orders) {
        QAction *a = menu->addAction(o.second);
        a->setCheckable(true);
        a->setChecked(descending == o.first);
        orderGroup->addAction(a);
        const bool desc = o.first;
        QObject::connect(a, &QAction::triggered, menu, [target, desc]() {
            if (!target || !target->view)
                return;
            target->view->setSortMode(target->view->properties()->sortColumn, desc);
            traceOrder(target);
        });
    }
    menu->addSeparator();
    QAction *dirsFirst = menu->addAction(i18n("Folders First"));
    dirsFirst->setCheckable(true);
    dirsFirst->setChecked(props->sortOptions & KrViewProperties::DirsFirst);
    QObject::connect(dirsFirst, &QAction::toggled, menu, [](bool on) {
        KrView::setDirsFirstForAll(on);
        trace(QStringLiteral("sort dirs-first=%1").arg(on ? 1 : 0));
    });
}

PaneroSortButton::PaneroSortButton(ListPanel *panel, QWidget *parent)
    : QToolButton(parent), m_panel(panel)
{
    setObjectName(QStringLiteral("panero_sort_button"));
    setAutoRaise(true);
    setFocusPolicy(Qt::NoFocus); // the keyboard stays in the file list
    setIcon(Icon(QStringLiteral("view-sort")));
    setText(i18n("Sort"));
    setAccessibleName(i18n("Sort"));
    setToolTip(i18n("Sort"));
    // the menu opens on a click; not setMenu(): no arrow next to the small icon
    auto *menu = new QMenu(this);
    connect(this, &QToolButton::clicked, this, [this, menu]() {
        setDown(true);
        menu->exec(mapToGlobal(rect().bottomLeft()));
        setDown(false);
    });
    connect(menu, &QMenu::aboutToShow, this, [this, menu]() {
        menu->clear();
        qDeleteAll(menu->findChildren<QActionGroup *>(QString(), Qt::FindDirectChildrenOnly));
        if (m_panel)
            m_panel->slotFocusOnMe(); // the menu acts on this panel; make it the active one
        PaneroSortMenu::fill(menu, m_panel);
        trace(QStringLiteral("sort menu shown (%1)").arg(PaneroSortMenu::describe(m_panel)));
    });
}

bool PaneroSortButton::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) // the tooltip names the current order
        setToolTip(i18n("Sort: %1", PaneroSortMenu::describe(m_panel)));
    const bool result = QToolButton::event(e);
    // GUI tests click the button: its place on the screen (PANERO_UI_TRACE)
    if ((e->type() == QEvent::Move || e->type() == QEvent::Resize || e->type() == QEvent::Show) && isVisible() && m_panel) {
        const QPoint center = mapToGlobal(rect().center());
        trace(QStringLiteral("sort-button %1 %2 %3")
                  .arg(m_panel->isLeft() ? QStringLiteral("left") : QStringLiteral("right"))
                  .arg(center.x())
                  .arg(center.y()));
    }
    return result;
}

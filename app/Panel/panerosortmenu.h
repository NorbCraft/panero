/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSORTMENU_H
#define PANEROSORTMENU_H

#include <QPointer>
#include <QToolButton>

class ListPanel;
class QMenu;

/**
 * Sorting without column headers (D-024): the thumbnail and brief views have no
 * header to click, so every panel has a Sort button in its path row, and the
 * empty-space context menu has the same "Sort By" submenu. Choices: Name,
 * Extension, Size, Modified, Type; ascending/descending; folders first.
 * A choice acts like a click on the column header (saved with the tab).
 */
namespace PaneroSortMenu
{
/// Fills @p menu with the sort choices for @p panel's view (the current ones checked).
void fill(QMenu *menu, ListPanel *panel);
/// "Name, ascending" - the panel's current sort order, for the tooltip
QString describe(ListPanel *panel);
}

/// The Sort button in a panel's path row.
class PaneroSortButton : public QToolButton
{
    Q_OBJECT
public:
    PaneroSortButton(ListPanel *panel, QWidget *parent);

protected:
    bool event(QEvent *e) override;

private:
    QPointer<ListPanel> m_panel;
};

#endif // PANEROSORTMENU_H

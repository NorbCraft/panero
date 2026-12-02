/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROVIEWERTOOLBAR_H
#define PANEROVIEWERTOOLBAR_H

#include <QToolBar>

/**
 * The image viewer's header bar (D-037): commands in groups, separated by
 * space, with the photo title centred between them. Users can reorder and
 * hide commands (right-click → Configure Toolbar); commands before the title
 * sit on the left, the rest on the right.
 */
class PaneroViewerToolbar : public QToolBar
{
public:
    /// What the user is doing; a gap separates neighbouring groups.
    enum class Group { Folder, Sorting, Title, Viewing, Changing, Details };

    explicit PaneroViewerToolbar(QWidget *parent);
    QAction *addCommand(const QString &id, Group group, const QIcon &icon, const QString &label);
    /// A configurable command shown as @p widget (for example a split button).
    QAction *addWidgetCommand(const QString &id, Group group, const QIcon &icon, const QString &label, QWidget *widget);
    /// The order before the user changes it; commands not listed follow.
    void setDefaultOrder(const QStringList &ids) { m_defaultOrder = ids; }
    void restoreCommands();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void showOptions(const QPoint &point);
    void configureCommands();
    QAction *addSpacer(bool expanding);
    QList<QAction *> m_commands;
    QList<QAction *> m_spacers;
    QStringList m_defaultOrder;
};

#endif

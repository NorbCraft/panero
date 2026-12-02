/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROVIEWERTOOLBAR_H
#define PANEROVIEWERTOOLBAR_H

#include <QToolBar>

/**
 * The image viewer's header bar (D-037): commands in groups, separated by
 * space. Users can reorder and hide commands (right-click → Configure
 * Toolbar); commands before the space sit on the left, the rest on the
 * right.
 */
class PaneroViewerToolbar : public QToolBar
{
public:
    /// What the user is doing; a gap separates neighbouring groups.
    enum class Group { Folder, Sorting, Space, Viewing, Changing, Details };

    explicit PaneroViewerToolbar(QWidget *parent);
    QAction *addCommand(const QString &id, Group group, const QIcon &icon, const QString &label);
    /// A configurable command shown as @p widget (for example a split button).
    QAction *addWidgetCommand(const QString &id, Group group, const QIcon &icon, const QString &label, QWidget *widget);
    /// The flexible space ("space"): commands before it sit on the left,
    /// the others on the right. It can be moved but not hidden.
    void addSpaceCommand();
    /// The order before the user changes it; commands not listed follow.
    void setDefaultOrder(const QStringList &ids) { m_defaultOrder = ids; }
    void restoreCommands();
    /// The shown commands in the user's order without the space; a null
    /// entry marks the gap between two groups (the full screen bar).
    QList<QAction *> visibleCommands() const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void showOptions(const QPoint &point);
    void configureCommands();
    QAction *addSpacer(bool expanding);
    QStringList savedList(const char *key, const QStringList &fallback) const;
    QList<QAction *> m_commands;
    QList<QAction *> m_spacers;
    QStringList m_defaultOrder;
};

#endif

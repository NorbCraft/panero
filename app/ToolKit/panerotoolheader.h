/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTOOLHEADER_H
#define PANEROTOOLHEADER_H

#include "panerobar.h"

#include <QHash>

class KConfigGroup;

/**
 * A tool's header bar (D-037, tool kit TOOLS-SPEC §1.1): commands in groups,
 * separated by space. Users can reorder and hide commands (right-click →
 * Configure Toolbar); commands before the space sit on the left, the rest on
 * the right. Each tool keeps its own order, icon size and text position in its
 * own settings group. What has no room in a narrow window is in a "…" menu
 * (PaneroBar).
 */
class PaneroToolHeader : public PaneroBar
{
public:
    /// What the user is doing (TOOLS-SPEC §1.1); a gap separates neighbouring groups.
    enum class Group {
        Navigate, ///< previous, next, the tool's own navigation
        Act,      ///< act on the file: mark, Trash
        Space,    ///< the space between the left and the right commands
        View,     ///< zoom, full screen, the layout
        Change,   ///< the tool's modes: Edit, Pages, Trim …
        Output,   ///< Print, Save, Share
        Details,  ///< Info
    };

    /// @p title names the tool in the header's menus ("Image Viewer");
    /// @p settingsGroup is where its arrangement is kept ("Image Viewer Header").
    PaneroToolHeader(const QString &title, const QString &settingsGroup, QWidget *parent);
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
    /// Where @p command is in the bar.
    QWidget *widgetFor(QAction *command) const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void showOptions(const QPoint &point);
    void configureCommands();
    void addSpacer(bool expanding);
    QStringList savedList(const char *key, const QStringList &fallback) const;
    // The tool's own settings group (D-037 for Photos: "Image Viewer Header").
    KConfigGroup settings() const;
    QList<QAction *> m_commands;
    QHash<QAction *, QAction *> m_items; // a command's place in the bar: its button
    QList<QAction *> m_spacers;
    QStringList m_defaultOrder;
    QString m_title;
    QString m_settingsGroup;
};

#endif

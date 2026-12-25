/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMODEBAR_H
#define PANEROMODEBAR_H

#include "panerobar.h"

#include <QToolButton>
#include <QWidget>

class PaneroHeaderButton;
class QButtonGroup;
class QLabel;
class QMainWindow;

/// A rounded, checkable chip (aspect ratios) or segment (tools).
class PaneroChip : public QToolButton
{
public:
    explicit PaneroChip(const QString &text, QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
};

/// One row of exclusive options drawn as a single segmented control.
class PaneroSegmented : public QWidget
{
    Q_OBJECT

public:
    explicit PaneroSegmented(QWidget *parent = nullptr);
    void addOption(const QString &text, const QString &toolTip = QString());
    int current() const;
    void setCurrent(int index);
    /// Its width where there is room; without room the options are as wide as their names.
    void setPreferredWidth(int width);
    QSize sizeHint() const override;

Q_SIGNALS:
    void currentChanged(int index);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QButtonGroup *m_group;
    int m_preferredWidth = 0;
};

/**
 * The header of a mode (tool kit, TOOLS-SPEC §1.1): Edit, Print, Pages,
 * Trim … replace the tool's header with their own while they are open. It
 * has no customizing; its parts are added from left to right: flat
 * buttons, gaps, a title, a segmented control and the accent button
 * (Save, Done, Print…) at the right end. In a narrow window it works as
 * PaneroBar says; the main command and what is added with addFixed() stay.
 */
class PaneroModeBar : public PaneroBar
{
public:
    /// Added hidden to the top of @p window; @p name is its object name.
    PaneroModeBar(const QString &title, const QString &name, QMainWindow *window);
    /// A flat button for @p action, 20 px icons.
    QToolButton *addButton(QAction *action, Qt::ToolButtonStyle style = Qt::ToolButtonIconOnly);
    /// A button with its name that is always there: Cancel, Close.
    QToolButton *addFixed(QAction *action);
    /// Space that grows: two of them centre what is between.
    void addStretch();
    void addGap(int width = 12);
    /// The bold title of the mode's step; the first to give room.
    QLabel *addTitle();
    /// The mode's main command, in the accent colour.
    PaneroHeaderButton *addPrimary(QAction *action);
};

#endif // PANEROMODEBAR_H

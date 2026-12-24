/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROBAR_H
#define PANEROBAR_H

#include <QLabel>
#include <QSet>
#include <QStringList>
#include <QToolBar>

class QMenu;
class QToolButton;

/// A line of text in a bar: the first to give room, with "…" at its end.
class PaneroBarLabel : public QLabel
{
public:
    explicit PaneroBarLabel(QWidget *parent);
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
};

/**
 * A bar of a tool (its header, a mode's bar) that also works in a narrow window
 * (review 10-4). Qt's own way hides the last buttons, Save and Cancel among them,
 * behind an arrow of a few pixels. Here, step by step:
 *  1. fields and titles give up their spare width;
 *  2. buttons with a name and an icon show the icon alone;
 *  3. commands go into the menu of a "…" button, in setOverflowOrder()'s order.
 * What cannot be in a menu (fields, labels, the choice of a mode's tools) and what
 * keep() names (Save, Cancel) always stays in the bar.
 */
class PaneroBar : public QToolBar
{
public:
    PaneroBar(const QString &title, QWidget *parent);
    /// @p widget never goes into the menu and never loses its name.
    void keep(QWidget *widget);
    /// The commands that go into the menu first, by their action's object name;
    /// the others follow, the last of the bar first.
    void setOverflowOrder(const QStringList &names);
    /// The commands that are in the "…" menu now (names as in setOverflowOrder).
    QStringList overflowing() const;
    QToolButton *moreButton() const { return m_more; }
    QSize minimumSizeHint() const override;

protected:
    bool event(QEvent *event) override;
    /// Space that grows, and a gap between groups; gaps at the edge of a group that
    /// is in the menu disappear.
    QAction *addSpace(bool grows, int width = 0);

private:
    struct Item;
    QList<Item> items() const;
    int roomFor(const QList<Item> &items, const QSet<QAction *> &inMenu, bool narrow, bool natural) const;
    bool canGo(QWidget *widget) const;
    QString nameOf(QAction *action, QWidget *widget) const;
    QList<QAction *> leavingOrder(const QList<Item> &items) const;
    void placeMore();
    void fit();
    void fillMenu();
    QAction *commandOf(QAction *action) const;
    void followCommands();
    QToolButton *m_more;
    QAction *m_moreAction = nullptr;
    QSet<QWidget *> m_kept;
    QStringList m_order;
    QSet<QAction *> m_inMenu;  // hidden here because there is no room
    QSet<QAction *> m_off;     // hidden because the tool hides their command
    QSet<QAction *> m_followed;
    QSet<QAction *> m_noGaps;  // gaps between groups that are not needed now
    bool m_fitting = false;
};

#endif // PANEROBAR_H

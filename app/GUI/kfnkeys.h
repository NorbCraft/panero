/*
    SPDX-FileCopyrightText: 2000 Shie Erlich <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2000 Rafi Yanai <krusader@users.sourceforge.net>
    SPDX-FileCopyrightText: 2004-2022 Krusader Krew <https://krusader.org>
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef KFNKEYS_H
#define KFNKEYS_H

// QtWidgets
#include <QAbstractButton>
#include <QAction>
#include <QPointer>
#include <QWidget>

class KrMainWindow;
class QHBoxLayout;

/**
 * Panero (D-024): one key of the function-key bar: an icon (Panero Line), the
 * word and a small key hint ("Copy  F5"). Narrow windows drop the hint first,
 * then the icon.
 */
class PaneroFnButton : public QAbstractButton
{
    Q_OBJECT
public:
    PaneroFnButton(QAction *action, const QString &word, const QString &iconName, QWidget *parent);

    /// what a key shows; the bar picks the same for all keys so they look alike
    enum Detail { Full, IconAndWord, WordOnly };
    void setDetail(Detail detail);
    int widthFor(Detail detail) const;

    QAction *action() const { return m_action; }
    QString word() const { return m_word; }
    QString keyHint() const;
    /// reloads the icon (light/dark)
    void updateIcon();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    bool event(QEvent *e) override;

private:
    QPointer<QAction> m_action;
    QString m_word;
    QString m_iconName;
    QIcon m_icon;
    bool m_hover = false;
    Detail m_detail = Full;
};

// Function Keys widget
///////////////////////
class KFnKeys : public QWidget
{
    Q_OBJECT

public:
    // constructor
    KFnKeys(QWidget *parent, KrMainWindow *mainWindow);
    void updateShortcuts();

    /// Panero (D-024): the one-panel bar (Rename, Edit, Copy, Cut, Paste, New
    /// Folder, Trash, Terminal, Quick View) instead of the two-panel one
    void setOnePanel(bool onePanel);
    /// Panero: F8 reads "Delete" where the active panel has no Trash (RL-1, D-045 B16)
    void setTrashAvailable(bool available);
    bool isOnePanel() const { return m_onePanel; }
    /// "Rename F2|View F3|..." - the keys shown (for tests and traces)
    QString describe() const;

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void rebuild();
    void fitDetail();
    PaneroFnButton *setup(QAction *action, const QString &text, const QString &iconName);

    KrMainWindow *mainWindow;
    QHBoxLayout *m_layout;
    QList<PaneroFnButton *> m_buttons;
    bool m_onePanel = false;
    bool m_trashAvailable = true;
};

#endif

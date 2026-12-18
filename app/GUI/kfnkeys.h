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
#include <QHash>
#include <QPointer>
#include <QWidget>

class KrMainWindow;
class QHBoxLayout;
class QTimer;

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
    /// the width the key's normal face needs (the bar's layout follows the normal faces)
    int widthFor(Detail detail) const;

    /// The key's face while Shift is held (the owner's dev.3 wish): its command on
    /// Shift and the same F key, in the same place; @p action null: an empty key
    void setShiftFace(QAction *action, const QString &word, const QString &iconName, const QString &hint);
    /// the width the Shift face needs
    int shiftWidthFor(Detail detail) const;
    /// shows the Shift face (@p detail: what fits in the key's place) or the normal one
    void setShifted(bool shifted, Detail detail = Full);

    QAction *action() const { return m_face.action; }
    QString word() const { return m_face.word; }
    QString keyHint() const;
    /// reloads the icon (light/dark)
    void updateIcon();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    bool event(QEvent *e) override;

private:
    struct Face {
        QPointer<QAction> action;
        QString word;
        QString iconName;
        QString hint; ///< empty: the action's own key
        QIcon icon;
    };
    static QString hintOf(const Face &face);
    int faceWidth(const Face &face, Detail detail) const;
    void watch(QAction *action);
    void syncState();

    Face m_normal;
    Face m_shift;
    Face m_face; ///< the face shown: the normal one, or the Shift one while Shift is held
    bool m_shifted = false;
    bool m_hover = false;
    Detail m_detail = Full;
    Detail m_shownDetail = Full;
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
    /// The owner's dev.3 wish: while Shift is held (a quarter second, alone), the bar
    /// shows the Shift+F commands; it goes back when Shift is let go
    bool showsShiftLayer() const { return m_shiftShown; }

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void rebuild();
    void fitDetail();
    void setShiftLayer(bool shown);
    /// gives @p button its Shift face: the command on Shift and the same F key
    void setShiftFace(PaneroFnButton *button);
    PaneroFnButton *setup(QAction *action, const QString &text, const QString &iconName);

    KrMainWindow *mainWindow;
    QHBoxLayout *m_layout;
    QList<PaneroFnButton *> m_buttons;
    QTimer *m_shiftTimer = nullptr;
    bool m_shiftShown = false;
    bool m_shiftFacesReady = false;
    QHash<int, QPointer<QAction>> m_shiftCommands; ///< Shift+F1…F12 → command

    bool m_onePanel = false;
    bool m_trashAvailable = true;
};

#endif

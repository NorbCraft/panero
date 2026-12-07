/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFIRSTSTART_H
#define PANEROFIRSTSTART_H

#include <QAbstractButton>
#include <QDialog>

#include "../compat/paneroqtcompat.h"

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QPushButton;
class QWidget;

/**
 * One of the three ways of working on the welcome page: a clickable card with a small
 * drawing of the panels, a title and two lines of explanation (D-045 B08).
 */
class PaneroChoiceCard : public QAbstractButton
{
    Q_OBJECT
public:
    enum Kind { TwoPanels, Commander, OnePanel };
    PaneroChoiceCard(Kind kind, const QString &title, const QString &text, QWidget *parent = nullptr);
    QSize sizeHint() const override;
    Kind kind() const { return m_kind; }

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(PaneroQt::EnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void paintDiagram(QPainter &p, const QRectF &area) const;
    Kind m_kind;
    QString m_text;
    bool m_hover = false;
};

/**
 * The welcome page for new users (D-045 B08, B09): how to work (two panels with the
 * classic click, two panels commander style, one panel), the appearance, and the
 * Krusader import when a Krusader configuration exists. Nothing is preselected for a
 * new user. "More options…" shows the look, icon theme, drive buttons and cloud.
 */
class PaneroFirstStart : public QDialog
{
    Q_OBJECT
public:
    /// New user (no "First Time=false" in panerorc): run the welcome page before the
    /// main window is created. Returns at once for existing users.
    static void runOnFirstStart();
    /// Help menu: shows the page for the running Panero, with the current choices
    /// (changes apply at once, look changes offer a restart).
    static void showFromHelp(QWidget *parent);

    explicit PaneroFirstStart(QWidget *parent = nullptr, bool offerKrusaderImport = false);
    /// Writes the choices (on Start).
    void save();
    /// The user asked to copy the Krusader settings (the cards are then not used).
    bool importKrusader() const;

private:
    void updateState();

    QButtonGroup *m_cards;
    QButtonGroup *m_theme;
    QCheckBox *m_import = nullptr;
    bool m_keepCommanderMarking = false;
    QWidget *m_more;
    QPushButton *m_moreButton;
    QPushButton *m_start;
    QCheckBox *m_paneroStyle;
    QComboBox *m_iconTheme = nullptr;
    QCheckBox *m_driveButtons;
    QCheckBox *m_cloud;
};

#endif // PANEROFIRSTSTART_H

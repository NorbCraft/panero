/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFIRSTSTART_H
#define PANEROFIRSTSTART_H

#include <QAbstractButton>
#include <QDialog>
#include <QList>
#include <QPair>
#include <QSet>
#include <QUrl>

#include "../compat/paneroqtcompat.h"

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QStackedWidget;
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
 * The first-start assistant (D-057 FS1, TOOLS-SPEC §7; before: one welcome page,
 * D-045 B08, B09): six short steps, each with Back, Skip and Next, and "Set Up
 * Later" that ends it at once:
 *  1. the way of working (three cards, nothing preselected for a new user) and the
 *     Krusader import when a Krusader configuration exists;
 *  2. the look (System, Light or Dark, Panero's look, the file icons, the list's size,
 *     the drive buttons);
 *  3. the folders (the pinned defaults, Recent, hidden files);
 *  4. cloud drives (the sidebar's Cloud section; Add Cloud… once the window is open);
 *  5. what opens with Panero (folders from other programs, the tools' files), each off
 *     by default;
 *  6. ready: three useful keys and the user guide.
 * Only the steps confirmed with Next are saved; a skipped step, and every step
 * after "Set Up Later", keeps the defaults. Linux only: steps 4 and 5.
 */
class PaneroFirstStart : public QDialog
{
    Q_OBJECT
public:
    /// New user (no "First Time=false" in panerorc): run the assistant before the
    /// main window is created. Returns at once for existing users.
    static void runOnFirstStart();
    /// The main window is shown: what the assistant left for then (Add Cloud…).
    static void afterStart(QWidget *window);
    /// Help menu: shows the assistant for the running Panero, with the current choices
    /// (changes apply at once, look changes offer a restart).
    static void showFromHelp(QWidget *parent);

    explicit PaneroFirstStart(QWidget *parent = nullptr, bool offerKrusaderImport = false);
    /// Writes the choices of the confirmed steps (at the end).
    void save();
    /// The user asked to copy the Krusader settings (the cards are then not used).
    bool importKrusader() const;

    enum Step { WorkingStep, LookStep, FoldersStep, CloudStep, OpenWithStep, ReadyStep };

private:
    QWidget *createWorkingStep(bool offerKrusaderImport);
    QWidget *createLookStep();
    QWidget *createFoldersStep();
    QWidget *createCloudStep();
    QWidget *createOpenWithStep();
    QWidget *createReadyStep();
    void addStep(Step step, QWidget *page);
    void goTo(int index);
    void next();
    void skip();
    void updateState();
    void updateReadyKeys();
    void trace(const QString &message) const;
    /// step 5's boxes for the window tests: "folders=0 photos=1 pdf=1 player=1"
    QString openWithState() const;

    const bool m_fromHelp;
    QStackedWidget *m_pages;
    QLabel *m_stepLabel;
    QList<Step> m_steps;   ///< the steps in this installation, in order
    QSet<int> m_confirmed; ///< the steps left with Next
    QPushButton *m_later;
    QPushButton *m_back;
    QPushButton *m_skip;
    QPushButton *m_next;

    QButtonGroup *m_cards;
    QCheckBox *m_import = nullptr;
    bool m_keepCommanderMarking = false;
    QButtonGroup *m_theme;
    QCheckBox *m_paneroStyle;
    QComboBox *m_iconTheme = nullptr;
    QButtonGroup *m_density;
    QCheckBox *m_driveButtons;
    QList<QPair<QUrl, QCheckBox *>> m_pins; ///< the default pins (new users)
    QCheckBox *m_recent;
    QCheckBox *m_hidden;
    QCheckBox *m_cloud = nullptr;
    QCheckBox *m_connectCloud = nullptr;
    QCheckBox *m_fileManager = nullptr;
    QList<QPair<QString, QCheckBox *>> m_programs; ///< tool id, switch
    QLabel *m_keys = nullptr;
};

#endif // PANEROFIRSTSTART_H

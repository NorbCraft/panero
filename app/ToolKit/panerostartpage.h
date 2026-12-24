/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSTARTPAGE_H
#define PANEROSTARTPAGE_H

#include <QIcon>
#include <QStringList>
#include <QWidget>

#include <functional>

class PaneroHeaderButton;
class QAction;
class QLabel;
class QListWidget;
class QPushButton;

/**
 * What a tool shows before it has a file (TOOLS-SPEC §1.5): its name, the button Open…,
 * the files it had last and a way to forget them. The same page in PDF, Text and the
 * Player (review 10-16).
 */
class PaneroStartPage : public QWidget
{
    Q_OBJECT
public:
    struct Setup {
        QString id; ///< "pdf": the names of the parts and the window tests' lines
        QString title;
        QString hint; ///< shown while there are no recent files
        QString clearTip;
        std::function<QStringList()> files; ///< the newest first; read when the page is shown
        std::function<QIcon(const QString &file)> icon;
    };

    PaneroStartPage(const Setup &setup, QWidget *parent);
    /// The button Open… does what @p action does.
    void setOpenAction(QAction *action);
    void refill();

Q_SIGNALS:
    void fileChosen(const QString &file);
    void clearRequested();

private:
    void showRecent();

    const Setup m_setup;
    PaneroHeaderButton *m_open = nullptr;
    QLabel *m_hint = nullptr;
    QListWidget *m_recent = nullptr;
    QPushButton *m_clear = nullptr;
};

#endif // PANEROSTARTPAGE_H

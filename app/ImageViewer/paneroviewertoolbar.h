/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROVIEWERTOOLBAR_H
#define PANEROVIEWERTOOLBAR_H

#include <QToolBar>

class PaneroViewerToolbar : public QToolBar
{
public:
    explicit PaneroViewerToolbar(QWidget *parent);
    QAction *addCommand(const QString &id, const QIcon &icon, const QString &label);
    void restoreCommands();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void showOptions(const QPoint &point);
    void configureCommands();
    QList<QAction *> m_commands;
};

#endif

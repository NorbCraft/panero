/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSHORTCUTSDIALOG_H
#define PANEROSHORTCUTSDIALOG_H

#include <QDialog>

class KXmlGuiWindow;
class QLabel;
class QLineEdit;
class QTreeWidget;

/**
 * Help > Keyboard Shortcuts (F1, D-024): every action of the main window that
 * has a shortcut, read live from its action collection (panel actions
 * included), grouped by the menu it is in, with a filter. "Change
 * Shortcuts..." opens the shortcut editor (options_configure_keybinding).
 * Not modal: it can stay open while working.
 */
class PaneroShortcutsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PaneroShortcutsDialog(KXmlGuiWindow *window);

    /// Open the overview (or bring the open one to the front).
    static void showFor(KXmlGuiWindow *window);

private:
    void fill();
    void applyFilter(const QString &text);

    KXmlGuiWindow *m_window;
    QLineEdit *m_filter;
    QTreeWidget *m_tree;
    QLabel *m_count;
};

#endif // PANEROSHORTCUTSDIALOG_H

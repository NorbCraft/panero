/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROCHOOSERPREVIEW_H
#define PANEROCHOOSERPREVIEW_H

#include <QString>

#include <functional>

class QWidget;

/**
 * Quick View beside the files of Panero's file chooser. The chooser is part of the tool
 * kit, which each tool's plugin has its own copy of, and Quick View is built on the tool
 * kit: so the program offers it through the application object, as it does the places of
 * the sidebar (PaneroPlacesSource). Without it the chooser has no Quick View button.
 */
class PaneroChooserPreview
{
public:
    struct File {
        QString path;
        QString icon;
        bool dir = false;
        qint64 size = -1;
        qint64 modified = -1; ///< seconds since 1970
    };
    virtual ~PaneroChooserPreview();

    /// The program's Quick View; null when it has none.
    static PaneroChooserPreview *instance();
    static void setInstance(PaneroChooserPreview *preview);

    /// A new pane in @p parent; @p closed runs when its close button is pressed. The
    /// functions below take such a pane.
    virtual QWidget *create(QWidget *parent, const std::function<void()> &closed) = 0;
    /// Shows @p file (an empty path: nothing); it is read in workers.
    virtual void show(QWidget *pane, const File &file) = 0;
    /// A file on a cloud drive waits for the user's word before it is loaded.
    virtual bool isWaiting(const QWidget *pane) const = 0;
    virtual void load(QWidget *pane) = 0;
    /// The keyboard goes to what is shown (to scroll, to play).
    virtual void focusContent(QWidget *pane) = 0;
    /// Esc closes something in the pane first (the find bar).
    virtual bool wantsEscape(const QWidget *pane) const = 0;
};

#endif // PANEROCHOOSERPREVIEW_H

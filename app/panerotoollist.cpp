/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotoollist.h"

#include "krusader.h"

#include <KXmlGui/KActionCollection>

#include <QAction>
#include <QApplication>
#include <QKeyEvent>

namespace
{
const char *const TrashAction = "F8_Delete";
// (by name: the shortcuts can be changed in the settings)
const char *const FileActions[] = {TrashAction,      "alternative delete", "F2_Rename",       "multirename",   "F3_View",      "F3_ViewDlg",
                                   "F4_Edit",        "F5_Copy",            "F5_Copy_Queue",   "F6_Move",       "F6_Move_Queue", "edit_cut",
                                   "edit_copy",      "properties",         "pack",            "unpack",        "test archives", "calculate",
                                   "create checksum", "match checksum",    "new symlink",     "new hardlink",  "redirect link"};

QAction *named(const char *name)
{
    return krApp ? krApp->actionCollection()->action(QLatin1String(name)) : nullptr;
}
}

PaneroToolList *PaneroToolList::focused()
{
    for (QWidget *widget = QApplication::focusWidget(); widget; widget = widget->parentWidget()) {
        if (auto *list = dynamic_cast<PaneroToolList *>(widget))
            return list;
    }
    return nullptr;
}

QAction *PaneroToolList::fileAction(const QKeyEvent *event)
{
    const QKeySequence keys(event->key() | int(event->modifiers() & ~Qt::KeypadModifier));
    for (const char *name : FileActions) {
        QAction *action = named(name);
        if (action && action->shortcuts().contains(keys))
            return action;
    }
    return nullptr;
}

bool PaneroToolList::isFileAction(const QAction *action)
{
    for (const char *name : FileActions) {
        if (action && action == named(name))
            return true;
    }
    return false;
}

void PaneroToolList::perform(const QAction *action)
{
    if (action && action == named(TrashAction))
        trashFromKey();
    else
        fileKeyRefused();
}

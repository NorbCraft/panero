/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroprogramtoolhost.h"

#include "JobMan/paneroactivity.h"
#include "JobMan/paneroundo.h"

#include <KLocalizedString>

#include <QAction>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QUrl>
#include <QWidget>

void PaneroProgramToolHost::recordUndo(const QString &text, const std::function<void()> &undo)
{
    PaneroUndo::self()->recordCommand(text, undo);
}

QAction *PaneroProgramToolHost::createUndoAction(QWidget *window)
{
    // As Photos' (paneroviewercontroller.cpp): Ctrl+Z in the tool's window
    // is Panero's one Undo, with its text ("Undo: Pages of Report.pdf").
    auto *undo = PaneroUndo::self();
    auto *action = new QAction(QIcon::fromTheme(QStringLiteral("edit-undo")), undo->undoText(), window);
    action->setShortcut(QKeySequence::Undo);
    action->setEnabled(undo->isUndoAvailable());
    QObject::connect(action, &QAction::triggered, undo, &PaneroUndo::undo);
    QObject::connect(undo, &PaneroUndo::undoAvailable, action, &QAction::setEnabled);
    QObject::connect(undo, &PaneroUndo::undoTextChanged, action, &QAction::setText);
    window->addAction(action);
    return action;
}

void PaneroProgramToolHost::showActivity(const QString &key, const QString &name, int percent, const std::function<void()> &cancel)
{
    PaneroActivityTransfer transfer;
    transfer.key = QStringLiteral("tool:") + key;
    transfer.name = name;
    transfer.source = QStringLiteral("files");
    transfer.percent = percent;
    transfer.cancel = cancel;
    transfer.writes = true;
    PaneroActivity::self()->setTransfer(transfer);
}

void PaneroProgramToolHost::endActivity(const QString &key, bool inPlace, const QString &name, const QString &show, const QString &error)
{
    PaneroActivity::self()->removeTransfer(QStringLiteral("tool:") + key);
    PaneroActivityEntry entry;
    entry.action = inPlace ? PaneroActivityEntry::Changed : PaneroActivityEntry::Created;
    entry.name = name;
    entry.source = QStringLiteral("files");
    entry.when = QDateTime::currentDateTime();
    if (!show.isEmpty()) {
        entry.show = QUrl::fromLocalFile(show);
        entry.where = i18nc("history: folder", "in %1", QDir(QFileInfo(show).path()).dirName());
    }
    entry.result = error.isEmpty() ? PaneroActivityEntry::Done : PaneroActivityEntry::Failed;
    entry.detail = error;
    PaneroActivity::self()->record(entry);
}

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerodeletequestion.h"
#include "paneropopup.h"

#include "../icon.h"
#include "../krglobal.h"
#include "../panerowording.h"

#include <QCheckBox>
#include <QPushButton>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KI18n/KLocalizedString>

namespace
{

bool permanent(PaneroDeleteQuestion::Kind kind)
{
    return kind != PaneroDeleteQuestion::Trash && kind != PaneroDeleteQuestion::TrashFromFolders;
}

/// "It is removed from OneDrive." (D-048)
QString removedFrom(const QString &drive, int count)
{
    return count == 1 ? i18n("It is removed from %1.", drive) : i18n("They are removed from %1.", drive);
}

} // namespace

PaneroDeleteQuestion::Answer PaneroDeleteQuestion::run(QWidget *parent, Kind kind, const QStringList &names, const QSet<QString> &folders,
                                                       const QString &cloudDrive, bool canSkip)
{
    const int count = int(names.size());
    QString title, consequence;
    switch (kind) {
    case Trash:
    case TrashFromFolders:
        title = PANERO_TEXT(i18np("Move this item to the Trash?", "Move these %1 items to the Trash?", count),
                            i18np("Move this item to the Recycle Bin?", "Move these %1 items to the Recycle Bin?", count));
        consequence = PANERO_TEXT(i18np("You can bring it back with Undo (Ctrl+Z) or from the Trash.",
                                         "You can bring them back with Undo (Ctrl+Z) or from the Trash.", count),
                                  i18np("You can bring it back with Undo (Ctrl+Z) or from the Recycle Bin.",
                                        "You can bring them back with Undo (Ctrl+Z) or from the Recycle Bin.", count));
        if (kind == TrashFromFolders)
            consequence = i18n("They are in different folders.") + QLatin1Char(' ') + consequence;
        if (!cloudDrive.isEmpty()) // KIO keeps a copy in the Trash on this computer
            consequence = removedFrom(cloudDrive, count) + QLatin1Char(' ') + consequence;
        break;
    case Permanent:
        title = i18np("Delete this item permanently?", "Delete these %1 items permanently?", count);
        consequence = cloudDrive.isEmpty() ? i18n("This cannot be undone.")
                                           : removedFrom(cloudDrive, count) + QLatin1Char(' ') + i18n("This cannot be undone.");
        break;
    case NoTrash:
        title = i18np("Delete this item permanently?", "Delete these %1 items permanently?", count);
        consequence = !cloudDrive.isEmpty()
            ? removedFrom(cloudDrive, count) + QLatin1Char(' ') + i18n("This cannot be undone.")
            : PANERO_TEXT(i18n("There is no Trash here (a server, a phone or an archive). This cannot be undone."),
                          i18n("There is no Recycle Bin here (a server, a phone or an archive). This cannot be undone."));
        break;
    case TooLargeForTrash:
        title = i18np("Delete this item permanently?", "Delete these %1 items permanently?", count);
        consequence = PANERO_TEXT(i18np("It is too large for the Trash. This cannot be undone.",
                                        "They are too large for the Trash. This cannot be undone.", count),
                                  i18np("It is too large for the Recycle Bin. This cannot be undone.",
                                        "They are too large for the Recycle Bin. This cannot be undone.", count));
        break;
    case SearchResults:
        title = i18np("Delete this file permanently from the disk?", "Delete these %1 files permanently from the disk?", count);
        consequence = i18n("Not only from these results. This cannot be undone.");
        break;
    case NonEmptyFolders:
        title = i18np("This folder is not empty. Delete it with everything in it?",
                      "These %1 folders are not empty. Delete them with everything in them?", count);
        consequence = i18n("This cannot be undone.");
        break;
    }

    PaneroPopup popup(parent, permanent(kind) ? PaneroPopup::Danger : PaneroPopup::Question, title, consequence);
    popup.setObjectName(QStringLiteral("paneroDeleteQuestion"));
    popup.setWindowTitle(permanent(kind) ? i18n("Delete Permanently") : PANERO_TEXT(i18n("Move to Trash"), i18n("Move to Recycle Bin")));
    if (!permanent(kind))
        popup.setBadgeIcon(Icon(QStringLiteral("user-trash")));
    popup.setItems(names, folders);

    QCheckBox *dontAsk = nullptr;
    if (kind == Trash && cloudDrive.isEmpty()) { // cloud drives always ask (D-048)
        dontAsk = popup.addCheckBox(i18n("Do not ask again"));
        dontAsk->setToolTip(PANERO_TEXT(i18n("Settings › Advanced › Confirm Trash"), i18n("Settings › Advanced › Confirm Recycle Bin")));
    }
    popup.addButton(i18n("Cancel"), QIcon(), Cancel + 1, PaneroPopup::Cancel);
    if (kind == NonEmptyFolders && canSkip) {
        QPushButton *skip = popup.addButton(i18np("&Skip This Folder", "&Skip These Folders", count), QIcon(), Skip + 1);
        skip->setToolTip(i18n("Delete the other items and keep these folders"));
    }
    popup.addButton(kind == NonEmptyFolders ? i18n("&Delete All")
                        : permanent(kind)   ? i18n("&Delete Permanently")
                                            : PANERO_TEXT(i18n("Move to &Trash"), i18n("Move to &Recycle Bin")),
                    Icon(permanent(kind) ? QStringLiteral("edit-delete") : QStringLiteral("user-trash")), Confirm + 1, PaneroPopup::Primary);
    // permanent deletion defaults to Cancel (PaneroPopup does so for Danger)

    const auto answer = static_cast<Answer>(popup.run() - 1);
    if (answer == Confirm && dontAsk && dontAsk->isChecked())
        KConfigGroup(static_cast<KConfigBase *>(krConfig), "Advanced").writeEntry("Confirm Trash", false);
    return answer;
}

bool PaneroDeleteQuestion::ask(QWidget *parent, Kind kind, const QStringList &names, const QSet<QString> &folders,
                               const QString &cloudDrive)
{
    return run(parent, kind, names, folders, cloudDrive, false) == Confirm;
}

PaneroDeleteQuestion::Answer PaneroDeleteQuestion::askNonEmptyFolders(QWidget *parent, const QStringList &folders, bool canSkip)
{
    const QSet<QString> all(folders.cbegin(), folders.cend());
    return run(parent, NonEmptyFolders, folders, all, QString(), canSkip);
}

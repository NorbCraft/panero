/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroofflineproblem.h"
#include "../Dialogs/paneropopup.h"
#include "panerobisync.h"
#include "panerocloud.h"
#include "panerooffline.h"

#include <KI18n/KLocalizedString>

namespace PaneroOfflineProblem
{
namespace
{
enum Choice { Go = 1, Other, No };

QString localBackups()
{
    return QStringLiteral("~/Cloud Offline/.panero-backup");
}

void repair(QWidget *parent, const QString &remote, const QString &pin, const QString &name)
{
    auto *offline = PaneroOffline::instance();
    const QString drive = PaneroCloud::instance()->entry(QLatin1String("rclone:") + remote).label;
    QString text = i18n("Panero compares the folder on this device and the one in %1 again. A file that is on one side only comes back "
                        "to the other, also one you deleted.", drive);
    text += QLatin1String("\n\n");
    text += offline->hasTimes(remote)
        ? i18n("Where a file differs, the newer version stays on both sides. The older one is kept in %1 on this device, or in %2 in %3.",
               localBackups(), PaneroBisync::cloudBackupFolder(), drive)
        : i18n("Where a file differs, the version in %1 stays, because %1 does not say when a file was changed. Your version is kept in %2.",
               drive, localBackups());
    PaneroPopup popup(parent, PaneroPopup::Question, i18n("Repair the synchronization of “%1”?", name), text);
    popup.addButton(i18n("Cancel"), QIcon(), No, PaneroPopup::Cancel);
    popup.addButton(i18n("Repair"), QIcon(), Go, PaneroPopup::Primary);
    if (popup.run() == Go)
        offline->repair(remote, pin);
}

void manyDeleted(QWidget *parent, const QString &remote, const QString &pin, const QString &name, const PaneroBisync::Result &problem)
{
    const QString drive = PaneroCloud::instance()->entry(QLatin1String("rclone:") + remote).label;
    QString heading, text;
    if (problem.inCloud) {
        heading = problem.deleted ? i18n("%1 of %2 files of “%3” were deleted in %4", problem.deleted, problem.total, name, drive)
                                  : i18n("All files of “%1” were deleted in %2", name, drive);
        text = problem.deleted ? i18n("Delete them on this device too? They are kept in %1.", localBackups())
                               : i18n("Delete them on this device too? They go to the Trash.");
    } else {
        heading = problem.deleted ? i18n("You deleted %1 of %2 files of “%3” on this device", problem.deleted, problem.total, name)
                                  : i18n("You deleted all files of “%1” on this device", name);
        text = i18n("Delete them in %1 too?", drive);
    }
    text += QLatin1String("\n\n") + i18n("Panero asks because more than half of the folder is concerned. Nothing is synchronized until you answer.");
    PaneroPopup popup(parent, PaneroPopup::Danger, heading, text);
    popup.addButton(i18n("Cancel"), QIcon(), No, PaneroPopup::Cancel);
    popup.addButton(i18n("Bring Them Back"), QIcon(), Other);
    popup.addButton(problem.inCloud ? i18n("Delete Here Too") : i18n("Delete There Too"), QIcon(), Go, PaneroPopup::Primary);
    const int answer = popup.run();
    if (answer != No)
        PaneroOffline::instance()->answerDeletions(remote, pin, answer == Go);
}

void cloudFolderMissing(QWidget *parent, const QString &remote, const QString &pin, const QString &name)
{
    const QString drive = PaneroCloud::instance()->entry(QLatin1String("rclone:") + remote).label;
    PaneroPopup popup(parent, PaneroPopup::Warning, i18n("“%1” is not in %2 any more", name, drive),
                      i18n("The folder was renamed, moved or removed there. The copy on this device is still complete.\n\n"
                           "Stop Keeping It moves the copy to the Trash; a folder with a new name can be kept again. "
                           "Put It Back uploads the copy under the old name."));
    popup.addButton(i18n("Cancel"), QIcon(), No, PaneroPopup::Cancel);
    popup.addButton(i18n("Put It Back"), QIcon(), Other);
    popup.addButton(i18n("Stop Keeping It"), QIcon(), Go, PaneroPopup::Primary);
    popup.setDefaultResult(No);
    const int answer = popup.run();
    if (answer == Other)
        PaneroOffline::instance()->repair(remote, pin);
    else if (answer == Go)
        PaneroOffline::instance()->stopKeeping(parent, remote, pin);
}
}

void solve(QWidget *parent, const QString &remote, const QString &pin)
{
    const PaneroBisync::Result problem = PaneroOffline::instance()->status(remote, pin).problem;
    const QString name = pin.isEmpty() ? PaneroCloud::instance()->entry(QLatin1String("rclone:") + remote).label : pin.section(QLatin1Char('/'), -1);
    switch (problem.outcome) {
    case PaneroBisync::Outcome::NeedsRepair:
        repair(parent, remote, pin, name);
        break;
    case PaneroBisync::Outcome::ManyDeleted:
        manyDeleted(parent, remote, pin, name, problem);
        break;
    case PaneroBisync::Outcome::CloudFolderMissing:
        cloudFolderMissing(parent, remote, pin, name);
        break;
    case PaneroBisync::Outcome::Done:
    case PaneroBisync::Outcome::TryAgain:
    case PaneroBisync::Outcome::WasEmpty:
        break;
    }
}

void solveFirst(QWidget *parent, const QString &remote)
{
    const auto *offline = PaneroOffline::instance();
    for (const QString &pin : offline->pins(remote)) {
        if (offline->status(remote, pin).needsAnswer()) {
            solve(parent, remote, pin);
            return;
        }
    }
}
}

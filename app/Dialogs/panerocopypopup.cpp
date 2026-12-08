/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerocopypopup.h"

#include "paneropopup.h"
#include "paneropopupparts.h"

#include "../krglobal.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShortcut>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KI18n/KLocalizedString>

#include <cstdio>

namespace
{
constexpr int MaxRecent = 8;
const char *PinGroup = "Panero Pins"; // PaneroNavigationDock's pinned folders
enum Answer { Cancelled = 1, Go, Later };

bool sameFolder(const QUrl &a, const QUrl &b)
{
    return a.matches(b, QUrl::StripTrailingSlash | QUrl::NormalizePathSegments);
}

/// a local folder that may be looked at in the GUI thread (D-018)
bool canLook(const QUrl &url)
{
    return url.isLocalFile() && !PaneroSlowPaths::isSlowPath(url.toLocalFile());
}

QString chipLabel(const QUrl &url)
{
    if (url.isLocalFile() && QDir::cleanPath(url.toLocalFile()) == QDir::homePath())
        return i18n("Home");
    const QString name = url.adjusted(QUrl::StripTrailingSlash).fileName();
    return name.isEmpty() ? url.toDisplayString(QUrl::PreferLocalFile) : name;
}
} // namespace

QList<QUrl> PaneroCopyPopup::recentDestinations()
{
    QList<QUrl> urls;
    for (const QString &s : KConfigGroup(krConfig, "Panero").readEntry("Recent Destinations", QStringList())) {
        const QUrl url(s);
        if (url.isValid())
            urls << url;
    }
    return urls;
}

void PaneroCopyPopup::rememberDestination(const QUrl &url)
{
    QStringList list;
    list << url.adjusted(QUrl::StripTrailingSlash).toString();
    for (const QUrl &u : recentDestinations()) {
        if (!sameFolder(u, url) && list.size() < MaxRecent)
            list << u.toString();
    }
    KConfigGroup group(krConfig, "Panero");
    group.writeEntry("Recent Destinations", list);
}

PaneroCopyPopup::Answer PaneroCopyPopup::ask(QWidget *parent, const QStringList &names, int folders, bool move, const QUrl &suggested,
                                             const QUrl &current, const QList<QUrl> &more)
{
    const int count = int(names.size());
    QString heading;
    if (count == 1)
        heading = move ? i18n("Move “%1”", names.first()) : i18n("Copy “%1”", names.first());
    else
        heading = move ? i18np("Move %1 item", "Move %1 items", count) : i18np("Copy %1 item", "Copy %1 items", count);
    PaneroPopup popup(parent, PaneroPopup::Question, heading, i18n("To the folder:"));
    popup.setObjectName(QStringLiteral("paneroCopyPopup"));
    popup.setBadgeIcon(QIcon::fromTheme(move ? QStringLiteral("edit-move") : QStringLiteral("edit-copy"),
                                        QIcon::fromTheme(QStringLiteral("edit-copy"))));

    auto *path = new PaneroPathField(&popup);
    path->setObjectName(QStringLiteral("paneroCopyPath"));
    popup.addContent(path);
    QLabel *hint = PaneroPopupParts::note(QString(), &popup);
    hint->hide();
    popup.addContent(hint);

    // chips: the folders chosen here before, the pinned folders, the panel's history
    QList<QUrl> candidates = recentDestinations();
    const int recentCount = int(candidates.size());
    const KConfigGroup pins(krConfig, PinGroup);
    QStringList pinUrls = pins.readEntry("Urls", QStringList());
    if (!pins.hasKey("Urls"))
        pinUrls << QUrl::fromLocalFile(QDir::homePath()).toString();
    for (const QString &u : pinUrls)
        candidates << QUrl(u);
    candidates << more;
    QList<QPair<QString, QString>> chips;
    QList<QUrl> listed;
    QUrl first = suggested;
    for (int i = 0; i < candidates.size(); ++i) {
        const QUrl &url = candidates.at(i);
        if (!url.isValid() || sameFolder(url, current) || sameFolder(url, suggested))
            continue;
        bool known = false;
        for (const QUrl &u : qAsConst(listed))
            known = known || sameFolder(u, url);
        if (known)
            continue;
        // gone? (only folders that can be looked at without waiting)
        if (canLook(url) && !QFileInfo(url.toLocalFile()).isDir())
            continue;
        listed << url;
        if (first.isEmpty() && i < recentCount)
            first = url; // one panel: the last folder used is the suggestion (never a guess)
        else
            chips << qMakePair(chipLabel(url), PaneroPathField::display(url));
    }
    if (!chips.isEmpty()) {
        popup.addContent(PaneroPopupParts::note(i18n("Recent and pinned"), &popup));
        auto *row = new PaneroChips(&popup);
        row->setObjectName(QStringLiteral("paneroCopyChips"));
        row->setChips(chips, QIcon::fromTheme(QStringLiteral("folder")));
        QObject::connect(row, &PaneroChips::chosen, path, [path](const QString &value) {
            path->setText(value);
            path->edit()->setFocus();
        });
        popup.addContent(row);
    }

    popup.addButton(i18n("Later"), QIcon::fromTheme(QStringLiteral("view-list-details")), Later, PaneroPopup::Secondary)
        ->setToolTip(i18n("Add to the queue; it starts when the operations before it are done (F2)"));
    popup.addButton(i18n("Cancel"), QIcon(), Cancelled, PaneroPopup::Cancel);
    QPushButton *go = popup.addButton(move ? i18n("Move") : i18n("Copy"),
                                      QIcon::fromTheme(move ? QStringLiteral("edit-move") : QStringLiteral("edit-copy")), Go, PaneroPopup::Primary);
    auto *queue = new QShortcut(QKeySequence(Qt::Key_F2), &popup);
    QObject::connect(queue, &QShortcut::activated, &popup, [&popup, go]() {
        if (go->isEnabled())
            popup.done(Later);
    });

    const bool oneFile = count == 1 && folders == 0;
    auto update = [&]() {
        const QUrl url = path->url(current);
        go->setEnabled(url.isValid() && !path->text().trimmed().isEmpty());
        QString text;
        if (url.isValid() && canLook(url) && !path->text().trimmed().endsWith(QLatin1Char('/'))) {
            const QFileInfo info(url.toLocalFile());
            if (info.exists() && !info.isDir())
                text = oneFile ? i18n("“%1” is a file: it will be replaced only if you agree.", info.fileName())
                               : i18n("“%1” is a file, not a folder.", info.fileName());
            else if (!info.exists())
                text = oneFile ? i18n("No folder “%1” there: the file is saved under this name.", info.fileName())
                               : i18n("The folder “%1” will be made.", info.fileName());
        }
        hint->setText(text);
        hint->setVisible(!text.isEmpty());
        popup.updateSize();
    };
    QObject::connect(path, &PaneroPathField::textChanged, &popup, update);
    path->setText(first.isValid() ? PaneroPathField::display(first) : QString());
    path->edit()->selectAll();
    popup.setInitialFocus(path->edit());
    update();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE")) {
        QStringList labels;
        for (const auto &chip : qAsConst(chips))
            labels << chip.first;
        fprintf(stderr, "ui: copy popup suggested=%s chips=[%s]\n", qPrintable(path->text()), qPrintable(labels.join(QLatin1Char('|'))));
    }

    const int result = popup.run();
    Answer answer;
    if (result != Go && result != Later)
        return answer;
    QUrl url = path->url(current);
    // a folder (into it), or for one file a path that is not a folder (a new name)
    bool intoFolder = !oneFile || !canLook(url) || path->text().trimmed().endsWith(QLatin1Char('/'))
        || QFileInfo(url.toLocalFile()).isDir();
    if (oneFile && canLook(url) && QFileInfo(url.toLocalFile()).isFile())
        intoFolder = false; // a file of that name: KIO asks before replacing it
    if (intoFolder) {
        url = url.adjusted(QUrl::StripTrailingSlash);
        url.setPath(url.path() + QLatin1Char('/'));
        rememberDestination(url);
    } else {
        rememberDestination(url.adjusted(QUrl::RemoveFilename));
    }
    answer.destination = url;
    answer.later = result == Later;
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: copy popup destination=%s later=%d\n", qPrintable(url.toDisplayString(QUrl::PreferLocalFile)),
                int(answer.later));
    return answer;
}

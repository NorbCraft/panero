/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerocopypopup.h"

#include "paneropopup.h"
#include "paneromessage.h"
#include "paneropopupparts.h"

#include "../krglobal.h"
#include "../FileSystem/paneroslowpaths.h"

#include <QDir>
#include <QFileInfo>
#include <QIcon>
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

namespace
{
/// what the folder pop-up asks (Copy, Move, Extract, Combine)
struct Spec {
    QString heading;
    QIcon badge;
    QString verb;
    QIcon verbIcon;
    QString name;          ///< object name and trace ("copy", "extract", …)
    bool offerLater = false;
    bool oneFile = false;  ///< one file: a path that is not a folder is its new name
    QUrl suggested;
    QUrl current;
    QList<QUrl> more;
};

PaneroCopyPopup::Answer runPopup(QWidget *parent, const Spec &spec)
{
    PaneroPopup popup(parent, PaneroPopup::Question, spec.heading, i18n("To the folder:"));
    const QString title = spec.name.left(1).toUpper() + spec.name.mid(1);
    popup.setObjectName(QStringLiteral("panero%1Popup").arg(title));
    popup.setBadgeIcon(spec.badge);

    auto *path = new PaneroPathField(&popup);
    path->setObjectName(QStringLiteral("panero%1Path").arg(title));
    popup.addContent(path);
    QLabel *hint = PaneroPopupParts::note(QString(), &popup);
    hint->hide();
    popup.addContent(hint);

    // chips: the folders chosen here before, the pinned folders, the panel's history
    QList<QUrl> candidates = PaneroCopyPopup::recentDestinations();
    const int recentCount = int(candidates.size());
    const KConfigGroup pins(krConfig, PinGroup);
    QStringList pinUrls = pins.readEntry("Urls", QStringList());
    if (!pins.hasKey("Urls"))
        pinUrls << QUrl::fromLocalFile(QDir::homePath()).toString();
    for (const QString &u : pinUrls)
        candidates << QUrl(u);
    candidates << spec.more;
    QList<QPair<QString, QString>> chips;
    QList<QUrl> listed;
    QUrl first = spec.suggested;
    for (int i = 0; i < candidates.size(); ++i) {
        const QUrl &url = candidates.at(i);
        if (!url.isValid() || sameFolder(url, spec.current) || sameFolder(url, spec.suggested))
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
        row->setObjectName(QStringLiteral("panero%1Chips").arg(title));
        row->setChips(chips, QIcon::fromTheme(QStringLiteral("folder")));
        QObject::connect(row, &PaneroChips::chosen, path, [path](const QString &value) {
            path->setText(value);
            path->edit()->setFocus();
        });
        popup.addContent(row);
    }

    if (spec.offerLater) {
        popup.addButton(i18n("Add to Queue"), QIcon::fromTheme(QStringLiteral("view-list-details")), Later, PaneroPopup::Secondary)
            ->setToolTip(i18n("It starts when the operations before it are done (F2)"));
    }
    popup.addButton(i18n("Cancel"), QIcon(), Cancelled, PaneroPopup::Cancel);
    QPushButton *go = popup.addButton(spec.verb, spec.verbIcon, Go, PaneroPopup::Primary);
    if (spec.offerLater) {
        auto *queue = new QShortcut(QKeySequence(Qt::Key_F2), &popup);
        QObject::connect(queue, &QShortcut::activated, &popup, [&popup, go]() {
            if (go->isEnabled())
                popup.done(Later);
        });
    }

    const bool oneFile = spec.oneFile;
    const QUrl current = spec.current;
    auto update = [&]() {
        const QUrl url = path->url(current);
        go->setEnabled(url.isValid() && !path->text().trimmed().isEmpty());
        QString text;
        if (url.isValid() && canLook(url) && !path->text().trimmed().endsWith(QLatin1Char('/'))) {
            const QFileInfo info(url.toLocalFile());
            if (info.exists() && !info.isDir())
                text = oneFile ? i18n("“%1” is a file: it will be replaced only if you agree.", info.fileName())
                               : i18n("“%1” is a file, not a folder.", info.fileName());
            else if (!info.exists() && oneFile && !info.dir().exists())
                text = i18n("The folder “%1” will be made, and the file is saved in it as “%2”.", QFileInfo(info.path()).fileName(), info.fileName());
            else if (!info.exists())
                text = oneFile ? i18n("No folder “%1” there: the file is saved under this name.", info.fileName())
                               : i18n("The folder “%1” will be made.", info.fileName());
        }
        // a file where the folder should be: nothing can go into it
        if (!oneFile && url.isValid() && canLook(url)) {
            const QFileInfo info(url.toLocalFile());
            if (info.exists() && !info.isDir())
                go->setEnabled(false);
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
        fprintf(stderr, "ui: %s popup suggested=%s chips=[%s]\n", qPrintable(spec.name), qPrintable(path->text()),
                qPrintable(labels.join(QLatin1Char('|'))));
    }

    const int result = popup.run();
    PaneroCopyPopup::Answer answer;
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
        PaneroCopyPopup::rememberDestination(url);
    } else {
        PaneroCopyPopup::rememberDestination(url.adjusted(QUrl::RemoveFilename));
    }
    answer.destination = url;
    // is the folder there? Only where that can be told without waiting; else the one who
    // copies looks (PaneroNewFolder)
    const QUrl folder = intoFolder ? url.adjusted(QUrl::StripTrailingSlash) : url.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
    if (folder.scheme() != QLatin1String("virt") && (!canLook(folder) || !QFileInfo::exists(folder.toLocalFile())))
        answer.newFolder = folder;
    answer.later = result == Later;
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: %s popup destination=%s later=%d\n", qPrintable(spec.name),
                qPrintable(url.toDisplayString(QUrl::PreferLocalFile)), int(answer.later));
    return answer;
}
} // namespace

PaneroCopyPopup::Answer PaneroCopyPopup::ask(QWidget *parent, const QStringList &names, int folders, bool move, const QUrl &suggested,
                                             const QUrl &current, const QList<QUrl> &more)
{
    const int count = int(names.size());
    Spec spec;
    if (count == 1)
        spec.heading = move ? i18n("Move “%1”", names.first()) : i18n("Copy “%1”", names.first());
    else
        spec.heading = move ? i18np("Move %1 item", "Move %1 items", count) : i18np("Copy %1 item", "Copy %1 items", count);
    spec.badge = QIcon::fromTheme(move ? QStringLiteral("edit-move") : QStringLiteral("edit-copy"), QIcon::fromTheme(QStringLiteral("edit-copy")));
    spec.verb = move ? i18n("Move") : i18n("Copy");
    spec.verbIcon = QIcon::fromTheme(move ? QStringLiteral("edit-move") : QStringLiteral("edit-copy"));
    spec.name = QStringLiteral("copy");
    spec.offerLater = true;
    spec.oneFile = count == 1 && folders == 0;
    spec.suggested = suggested;
    spec.current = current;
    spec.more = more;
    return runPopup(parent, spec);
}

QUrl PaneroCopyPopup::askFolder(QWidget *parent, const QString &heading, const QString &verb, const QIcon &icon, const QString &name,
                                const QUrl &suggested, const QUrl &current, const QList<QUrl> &more)
{
    Spec spec;
    spec.heading = heading;
    spec.badge = icon;
    spec.verb = verb;
    spec.verbIcon = icon;
    spec.name = name;
    spec.suggested = suggested;
    spec.current = current;
    spec.more = more;
    QUrl url = runPopup(parent, spec).destination;
    // the hint said it: a folder that is not there is made (local folders; others by the job)
    if (!url.isEmpty() && canLook(url) && !QFileInfo::exists(url.toLocalFile()) && !QDir().mkpath(url.toLocalFile())) {
        PaneroMessage::error(parent, i18n("Panero cannot make the folder “%1”.", url.toDisplayString(QUrl::PreferLocalFile | QUrl::StripTrailingSlash)));
        return QUrl();
    }
    return url;
}

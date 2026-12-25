/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneropropertiespopup.h"

#include "paneromessage.h"
#include "paneropopup.h"
#include "paneropopupparts.h"

#include "../FileSystem/paneroslowpaths.h"
#include "../ToolKit/panerowinopen.h"
#include "../panerowording.h"
#include "../ToolKit/panerolabel.h"

#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QPushButton>

#include <KCoreAddons/KUser>
#include <KI18n/KLocalizedString>
#include <KIOCore/KFileItem>
#include <KIOCore/KIO/Global>
#include <KIOWidgets/KPropertiesDialog>
#include <KService/KApplicationTrader>

#include <cstdio>

namespace
{
QString when(const QDateTime &time)
{
    return time.isValid() ? QLocale().toString(time.toLocalTime(), QLocale::ShortFormat) : QString();
}

/// others' read and write: 0 not open it, 1 view it, 2 change it; -1 none of these
int othersCan(QFile::Permissions p)
{
    const bool r = p & QFile::ReadOther;
    const bool w = p & QFile::WriteOther;
    if (!r && !w)
        return 0;
    if (r && !w)
        return 1;
    if (r && w)
        return 2;
    return -1;
}
} // namespace

bool PaneroPropertiesPopup::ask(QWidget *parent, const KFileItem &item, const std::function<void(const QString &)> &rename)
{
    const QUrl url = item.url();
    const bool folder = item.isDir();
    const QString path = url.isLocalFile() ? url.toLocalFile() : QString();
    // permissions only where they can be looked at and set at once (D-018), and by the owner
    bool canSet = !path.isEmpty() && !PaneroSlowPaths::isSlowPath(path) && !item.isLink();
#ifdef Q_OS_WIN
    canSet = false;
#endif
    const bool mine = item.user() == KUser().loginName();
    const QFile::Permissions before = canSet ? QFileInfo(path).permissions() : QFile::Permissions();

    enum { Save = 1, Cancelled, All };
    PaneroPopup popup(parent, PaneroPopup::Information, QString());
    popup.setObjectName(QStringLiteral("paneroProperties"));
    popup.setWindowTitle(i18n("Properties of “%1”", item.name()));
    popup.setBadgeIcon(QIcon::fromTheme(item.iconName(), QIcon::fromTheme(QStringLiteral("unknown"))));
    popup.setMinimumWidth(500);

    auto *name = new QLineEdit(item.name(), &popup);
    name->setObjectName(QStringLiteral("paneroPropertiesName"));
    PaneroPopupParts::styleField(name);
    popup.addContent(name);
    QLabel *problem = PaneroPopupParts::problemLine(&popup);
    popup.addContent(problem);
    QString facts = item.mimeComment();
    if (!folder)
        facts = i18nc("kind · size", "%1 · %2", facts, KIO::convertSize(item.size()));
    if (item.isLink())
        facts = i18nc("kind · where a link points", "%1 · a link to %2", facts, item.linkDest());
    popup.addContent(PaneroPopupParts::note(facts, &popup));

    QList<QPair<QString, QWidget *>> rows;
    const QUrl where = url.adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash);
    auto *whereLabel = new QLabel(PaneroPathField::display(where), &popup);
    whereLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rows << qMakePair(i18n("Where"), static_cast<QWidget *>(whereLabel));
    rows << qMakePair(i18n("Changed"), static_cast<QWidget *>(new QLabel(when(item.time(KFileItem::ModificationTime)), &popup)));
    const QDateTime created = item.time(KFileItem::CreationTime);
    if (created.isValid())
        rows << qMakePair(i18n("Created"), static_cast<QWidget *>(new QLabel(when(created), &popup)));

    // the program that opens it (a file's kind); the new one is set on Save
    KService::Ptr opener;
    KService::Ptr chosen;
#ifdef Q_OS_WIN
    if (!folder && !path.isEmpty()) {
        auto *opens = new QWidget(&popup);
        auto *box = new QHBoxLayout(opens);
        box->setContentsMargins(0, 0, 0, 0);
        const QString now = PaneroWinOpen::programFor(path);
        box->addWidget(new QLabel(now.isEmpty() ? i18n("No program") : now, opens), 1);
        auto *change = new QPushButton(i18n("Change…"), opens);
        change->setObjectName(QStringLiteral("paneroPropertiesOpener"));
        change->setAutoDefault(false);
        change->setToolTip(i18n("The program that opens every file of this kind"));
        QObject::connect(change, &QPushButton::clicked, &popup, [&popup, path]() { PaneroWinOpen::chooseProgram(path, &popup); });
        box->addWidget(change);
        rows << qMakePair(i18n("Opens with"), opens);
    }
#else
    if (!folder) {
        opener = KApplicationTrader::preferredService(item.mimetype());
        auto *opens = new QWidget(&popup);
        auto *box = new QHBoxLayout(opens);
        box->setContentsMargins(0, 0, 0, 0);
        auto *icon = new QLabel(opens);
        auto *label = new QLabel(opens);
        auto show = [icon, label](const KService::Ptr &service) {
            icon->setPixmap(QIcon::fromTheme(service ? service->icon() : QStringLiteral("unknown")).pixmap(16, 16));
            label->setText(service ? service->name() : i18n("No program"));
        };
        show(opener);
        box->addWidget(icon);
        box->addWidget(label, 1);
        const KService::List services = KApplicationTrader::queryByMimeType(item.mimetype());
        auto *change = new QPushButton(i18n("Change…"), opens);
        change->setObjectName(QStringLiteral("paneroPropertiesOpener"));
        change->setAutoDefault(false);
        change->setEnabled(!services.isEmpty());
        change->setToolTip(i18n("The program that opens every file of this kind"));
        QObject::connect(change, &QPushButton::clicked, &popup, [&chosen, services, change, show]() {
            QMenu menu(change);
            for (const KService::Ptr &service : services) {
                QAction *action = menu.addAction(QIcon::fromTheme(service->icon()), paneroLabel(service->name()));
                QObject::connect(action, &QAction::triggered, change, [&chosen, service, show]() {
                    chosen = service;
                    show(service);
                });
            }
            menu.exec(change->mapToGlobal(QPoint(0, change->height())));
        });
        box->addWidget(change);
        rows << qMakePair(i18n("Opens with"), opens);
    }
#endif

    PaneroSegments *others = nullptr;
    QCheckBox *program = nullptr;
    if (canSet) {
        others = new PaneroSegments({i18n("Not open it"), i18n("View it"), i18n("Change it")}, othersCan(before), &popup);
        others->setObjectName(QStringLiteral("paneroPropertiesOthers"));
        others->setEnabled(mine);
        others->setToolTip(mine ? i18n("People other than you and your group") : i18n("Only its owner can change this"));
        rows << qMakePair(i18n("Others can"), static_cast<QWidget *>(others));
        if (!folder) {
            program = new QCheckBox(i18n("Run as a program"), &popup);
            program->setObjectName(QStringLiteral("paneroPropertiesProgram"));
            program->setChecked(before & QFile::ExeOwner);
            program->setEnabled(mine);
            rows << qMakePair(QString(), static_cast<QWidget *>(program));
        }
    }
    popup.addContent(PaneroPopupParts::form(&popup, rows));

    popup.addButton(i18n("All Properties…"), QIcon::fromTheme(QStringLiteral("document-properties")), All, PaneroPopup::Secondary)
        ->setToolTip(PANERO_TEXT(i18n("Owner, group, special permissions and checksums"), i18n("Windows' own window: security, details, previous versions")));
    popup.addButton(i18n("Cancel"), QIcon(), Cancelled, PaneroPopup::Cancel);
    QPushButton *save = popup.addButton(i18n("Save"), QIcon(), Save, PaneroPopup::Primary);

    auto check = [&]() {
        const QString text = name->text().trimmed();
        const bool exists = text != item.name() && !path.isEmpty() && !PaneroSlowPaths::isSlowPath(path)
            && QFileInfo::exists(QDir(QFileInfo(path).path()).filePath(text));
        const QString trouble = text == item.name() ? QString() : PaneroPopupParts::nameProblem(text, exists, folder);
        PaneroPopupParts::setProblem(problem, trouble);
        save->setEnabled(trouble.isEmpty() && !text.isEmpty());
    };
    QObject::connect(name, &QLineEdit::textChanged, &popup, check);
    popup.setInitialFocus(name);
    const int dot = folder ? -1 : item.name().lastIndexOf(QLatin1Char('.'));
    name->setSelection(0, dot > 0 ? dot : item.name().size());
    check();

    const int answer = popup.run();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: properties answer=%d name=%s others=%d program=%d opener=%s\n", answer, qPrintable(name->text().trimmed()),
                others ? others->current() : -2, program ? int(program->isChecked()) : -1,
                qPrintable(chosen ? chosen->desktopEntryName() : QString()));
    if (answer == All && !path.isEmpty() && PaneroWinOpen::showProperties(path, parent))
        return false;
    if (answer == All) {
        auto *dialog = new KPropertiesDialog(item, parent);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->show();
        return false;
    }
    if (answer != Save)
        return false;

    bool changed = false;
    if (canSet && mine) {
        QFile::Permissions after = before;
        const int can = others->current();
        if (can >= 0 && can != othersCan(before)) {
            after &= ~(QFile::ReadOther | QFile::WriteOther | QFile::ExeOther);
            if (can >= 1)
                after |= QFile::ReadOther;
            if (can == 2)
                after |= QFile::WriteOther;
            // a folder needs "x" to be looked into; a program to be run
            if (can >= 1 && (folder || (after & QFile::ExeOwner)))
                after |= QFile::ExeOther;
        }
        if (program && program->isChecked() != bool(before & QFile::ExeOwner)) {
            if (program->isChecked()) {
                after |= QFile::ExeOwner | QFile::ExeUser;
                if (after & QFile::ReadGroup)
                    after |= QFile::ExeGroup;
                if (after & QFile::ReadOther)
                    after |= QFile::ExeOther;
            } else {
                after &= ~(QFile::ExeOwner | QFile::ExeUser | QFile::ExeGroup | QFile::ExeOther);
            }
        }
        if (after != before) {
            if (!QFile::setPermissions(path, after)) {
                PaneroMessage::error(parent, i18n("Panero cannot change who may use “%1”.", item.name()));
                return false;
            }
            changed = true;
        }
    }
    if (chosen && (!opener || chosen->storageId() != opener->storageId())) {
        KApplicationTrader::setPreferredService(item.mimetype(), chosen);
        changed = true;
    }
    const QString newName = name->text().trimmed();
    if (newName != item.name()) {
        rename(newName);
        changed = true;
    }
    return changed;
}

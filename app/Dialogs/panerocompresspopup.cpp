/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerocompresspopup.h"

#include "paneromessage.h"
#include "paneropopup.h"
#include "paneropopupparts.h"

#include "../Archive/krarchandler.h"
#include "../FileSystem/paneroslowpaths.h"
#include "../krglobal.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>
#include <KI18n/KLocalizedString>

#include <cstdio>

namespace
{
/// a local folder that may be looked at in the GUI thread (D-018)
bool canLook(const QUrl &url)
{
    return url.isLocalFile() && !PaneroSlowPaths::isSlowPath(url.toLocalFile());
}

/// the kinds the installed packers can make, the usual ones first
QStringList kinds()
{
    const QStringList packers = KrArcHandler::configuredPackers();
    auto has = [&packers](const char *name) { return packers.contains(QLatin1String(name)); };
    QStringList list;
    if (has("zip"))
        list << QStringLiteral("zip");
    if (has("7z"))
        list << QStringLiteral("7z");
    if (has("tar") && has("gzip"))
        list << QStringLiteral("tar.gz");
    if (has("tar") && has("xz"))
        list << QStringLiteral("tar.xz");
    if (has("tar") && has("bzip2"))
        list << QStringLiteral("tar.bz2");
    if (has("tar"))
        list << QStringLiteral("tar");
#ifndef Q_OS_WIN // (7-Zip only reads it)
    if (has("tar") && has("lzma"))
        list << QStringLiteral("tar.lzma");
#endif
    if (has("rar"))
        list << QStringLiteral("rar");
    if (has("zip"))
        list << QStringLiteral("cbz");
    if (has("rar"))
        list << QStringLiteral("cbr");
    if (has("lha"))
        list << QStringLiteral("lha");
    if (has("arj"))
        list << QStringLiteral("arj");
    return list;
}

bool takesPassword(const QString &type)
{
    return type == QLatin1String("7z") || type == QLatin1String("zip") || type == QLatin1String("rar") || type == QLatin1String("arj");
}

bool takesLevel(const QString &type)
{
    return takesPassword(type);
}

bool takesParts(const QString &type)
{
    return type == QLatin1String("rar") || type == QLatin1String("arj");
}
} // namespace

QString PaneroCompressPopup::switchesProblem(const QString &switches)
{
    const QString args = switches.trimmed();
    bool first = true;
    QChar quote = QChar::Null;
    for (int i = 0; i < args.length(); i++) {
        const QChar ch(args[i]);
        if (ch.isSpace())
            continue;
        if (ch == quote) {
            quote = QChar::Null;
            continue;
        }
        if (first && ch != QLatin1Char('-'))
            return i18n("The packer's options start with “-”.");
        first = false;
        if (quote == QLatin1Char('"'))
            continue;
        if (quote == QChar::Null && (ch == QLatin1Char('\'') || ch == QLatin1Char('"')))
            quote = ch;
        if (ch == QLatin1Char('\\')) {
            if (i == args.length() - 1)
                return i18n("The packer's options cannot end with “\\”.");
            i++;
        }
    }
    if (quote != QChar::Null)
        return i18n("A quotation mark in the packer's options is not closed.");
    return QString();
}

PaneroCompressPopup::Answer PaneroCompressPopup::ask(QWidget *parent, const QStringList &items, const QString &name, const QUrl &suggested,
                                                     const QUrl &current)
{
    Answer answer;
    const QStringList types = kinds();
    if (types.isEmpty()) {
        PaneroMessage::error(parent, i18n("Panero finds no program to make archives. Install zip or 7zip, or choose the programs in "
                                          "Settings, Archives."));
        return answer;
    }
    KConfigGroup archives(krConfig, "Archives");

    const QString heading = items.size() == 1 ? i18n("Compress “%1”", items.first())
                                              : i18np("Compress %1 item", "Compress %1 items", items.size());
    PaneroPopup popup(parent, PaneroPopup::Question, heading);
    popup.setObjectName(QStringLiteral("paneroCompress"));
    popup.setBadgeIcon(QIcon::fromTheme(QStringLiteral("archive-insert")));
    popup.setMinimumWidth(540);

    // name and kind
    auto *nameRow = new QWidget(&popup);
    auto *nameBox = new QHBoxLayout(nameRow);
    nameBox->setContentsMargins(0, 0, 0, 0);
    nameBox->setSpacing(6);
    auto *nameField = new QLineEdit(name, nameRow);
    nameField->setObjectName(QStringLiteral("paneroCompressName"));
    PaneroPopupParts::styleField(nameField);
    auto *kind = new QComboBox(nameRow);
    kind->setObjectName(QStringLiteral("paneroCompressKind"));
    for (const QString &type : types)
        kind->addItem(QLatin1Char('.') + type, type);
    const int last = types.indexOf(archives.readEntry("lastUsedPacker", QString()));
    kind->setCurrentIndex(last >= 0 ? last : 0);
    PaneroPopupParts::styleField(kind);
    nameBox->addWidget(nameField, 1);
    nameBox->addWidget(kind);
    auto *path = new PaneroPathField(&popup);
    path->setObjectName(QStringLiteral("paneroCompressPath"));
    path->setText(PaneroPathField::display(suggested));
    popup.addContent(PaneroPopupParts::form(&popup, {{i18n("Name"), nameRow}, {i18n("Save in"), path}}));
    QLabel *problem = PaneroPopupParts::problemLine(&popup);
    popup.addContent(problem);
    QLabel *hint = PaneroPopupParts::note(QString(), &popup);
    popup.addContent(hint);

    // more options: only what the chosen kind has
    auto *more = new PaneroMoreOptions(QStringLiteral("Compress"), &popup);
    auto *extra = new QWidget(&popup);
    auto *password = new QLineEdit(extra);
    password->setObjectName(QStringLiteral("paneroCompressPassword"));
    password->setEchoMode(QLineEdit::Password);
    password->setPlaceholderText(i18n("No password"));
    PaneroPopupParts::styleField(password);
    QAction *reveal = password->addAction(QIcon::fromTheme(QStringLiteral("view-visible")), QLineEdit::TrailingPosition);
    reveal->setToolTip(i18n("Show the password"));
    QObject::connect(reveal, &QAction::triggered, password, [password]() {
        password->setEchoMode(password->echoMode() == QLineEdit::Password ? QLineEdit::Normal : QLineEdit::Password);
    });
    auto *hideNames = new QCheckBox(i18n("Hide the file names too"), extra);
    auto *level = new PaneroSegments({i18n("Fast"), i18n("Normal"), i18n("Smallest")}, 1, extra);
    auto *partsRow = new QWidget(extra);
    auto *partsBox = new QHBoxLayout(partsRow);
    partsBox->setContentsMargins(0, 0, 0, 0);
    auto *parts = new QCheckBox(i18n("Parts of"), partsRow);
    auto *partSize = new QSpinBox(partsRow);
    partSize->setRange(1, 1000000);
    partSize->setValue(700);
    partSize->setSuffix(i18nc("size unit after a number", " MB"));
    PaneroPopupParts::styleField(partSize);
    partsBox->addWidget(parts);
    partsBox->addWidget(partSize);
    partsBox->addStretch(1);
    auto *switches = new QLineEdit(extra);
    switches->setObjectName(QStringLiteral("paneroCompressSwitches"));
    switches->setPlaceholderText(i18n("For example -x*.tmp"));
    PaneroPopupParts::styleField(switches);
    auto *extraBox = new QVBoxLayout(extra);
    extraBox->setContentsMargins(0, 0, 0, 0);
    extraBox->addWidget(PaneroPopupParts::form(extra, {{i18n("Password"), password},
                                                       {QString(), hideNames},
                                                       {i18n("Compression"), level},
                                                       {QString(), partsRow},
                                                       {i18n("Packer options"), switches}}));
    more->setContent(extra);
    popup.addContent(more);

    popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
    QPushButton *go = popup.addButton(i18n("Compress"), QIcon::fromTheme(QStringLiteral("archive-insert")), 1, PaneroPopup::Primary);

    auto type = [&]() { return kind->currentData().toString(); };
    auto archiveUrl = [&]() {
        QUrl folder = path->url(current).adjusted(QUrl::StripTrailingSlash);
        folder.setPath(folder.path() + QLatin1Char('/') + nameField->text().trimmed() + QLatin1Char('.') + type());
        return folder;
    };
    QString existing; // what happens to an archive that is there: "add" or "replace"
    auto update = [&]() {
        existing.clear();
        const QString t = type();
        password->setEnabled(takesPassword(t));
        password->setToolTip(takesPassword(t) ? QString() : i18n("Only 7z, zip, rar and arj archives have a password"));
        hideNames->setVisible(t == QLatin1String("rar"));
        level->setEnabled(takesLevel(t));
        partsRow->setVisible(takesParts(t));
        partSize->setEnabled(parts->isChecked());

        const QString n = nameField->text().trimmed();
        const QUrl folder = path->url(current);
        QString trouble;
        QString note;
        QString verb = i18n("Compress");
        if (n.contains(QLatin1Char('/')))
            trouble = i18n("A name cannot contain “/”.");
        else if (folder.scheme() == QLatin1String("virt"))
            trouble = i18n("An archive cannot be saved in a search result.");
        else if ((t == QLatin1String("zip") || t == QLatin1String("cbz")) && !KrArcHandler::plainPassword(password->text()))
            trouble = i18n("A password for a zip can only have the letters A to Z, digits and plain signs. A 7z takes any.");
        else if (!switches->text().trimmed().isEmpty())
            trouble = PaneroCompressPopup::switchesProblem(switches->text());
        if (trouble.isEmpty() && !n.isEmpty() && canLook(folder)) {
            const QFileInfo dir(folder.toLocalFile());
            const QFileInfo archive(archiveUrl().toLocalFile());
            if (dir.exists() && !dir.isDir()) {
                trouble = i18n("“%1” is a file, not a folder.", dir.fileName());
            } else if (!dir.exists()) {
                note = i18n("The folder “%1” will be made.", dir.fileName());
            } else if (archive.isDir()) {
                trouble = i18n("A folder named “%1” is already there.", archive.fileName());
            } else if (archive.exists()) {
                if (t == QLatin1String("zip")) {
                    note = i18n("“%1” is already there: the items are added to it, and ones with the same names are replaced.",
                                archive.fileName());
                    verb = i18n("Add to It");
                    existing = QStringLiteral("add");
                } else {
                    note = i18n("“%1” is already there: it is replaced.", archive.fileName());
                    verb = i18n("Replace");
                    existing = QStringLiteral("replace");
                }
            }
        }
        PaneroPopupParts::setProblem(problem, trouble);
        hint->setText(note);
        hint->setVisible(!note.isEmpty());
        go->setText(verb);
        go->setEnabled(trouble.isEmpty() && !n.isEmpty() && !path->text().trimmed().isEmpty() && folder.isValid());
        popup.updateSize();
    };
    QObject::connect(nameField, &QLineEdit::textChanged, &popup, update);
    QObject::connect(path, &PaneroPathField::textChanged, &popup, update);
    QObject::connect(kind, QOverload<int>::of(&QComboBox::currentIndexChanged), &popup, update);
    QObject::connect(parts, &QCheckBox::toggled, &popup, update);
    QObject::connect(switches, &QLineEdit::textChanged, &popup, update);
    QObject::connect(password, &QLineEdit::textChanged, &popup, update);
    popup.setInitialFocus(nameField);
    nameField->selectAll();
    update();

    const int result = popup.run();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: compress popup answer=%d archive=%s verb=%s\n", result,
                qPrintable(archiveUrl().toDisplayString(QUrl::PreferLocalFile)), qPrintable(KLocalizedString::removeAcceleratorMarker(go->text())));
    if (result != 1)
        return answer;

    const QString t = type();
    if (!existing.isEmpty())
        answer.options[QStringLiteral("Existing")] = existing;
    if (takesPassword(t) && !password->text().isEmpty()) {
        answer.options[QStringLiteral("Password")] = password->text();
        if (t == QLatin1String("rar") && hideNames->isChecked())
            answer.options[QStringLiteral("EncryptHeaders")] = QStringLiteral("1");
    }
    if (takesLevel(t) && level->current() != 1)
        answer.options[QStringLiteral("CompressionLevel")] = QString::number(level->current() == 0 ? 1 : 9);
    if (takesParts(t) && parts->isChecked())
        answer.options[QStringLiteral("VolumeSize")] = QString::number(qulonglong(partSize->value()) * 1000000ULL);
    const QString args = switches->text().trimmed();
    if (!args.isEmpty())
        answer.options[QStringLiteral("CommandLineSwitches")] = args;

    archives.writeEntry("lastUsedPacker", t);
    QStringList history = archives.readEntry("Command Line Switches", QStringList());
    if (!args.isEmpty()) {
        history.removeAll(args);
        history.prepend(args);
        archives.writeEntry("Command Line Switches", history.mid(0, 10));
    }

    const QUrl folder = path->url(current);
    if (canLook(folder) && !QFileInfo::exists(folder.toLocalFile()) && !QDir().mkpath(folder.toLocalFile())) {
        PaneroMessage::error(parent, i18n("Panero cannot make the folder “%1”.", folder.toDisplayString(QUrl::PreferLocalFile)));
        return answer;
    }
    answer.archive = archiveUrl();
    answer.type = t;
    return answer;
}

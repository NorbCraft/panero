/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosettingstransfer.h"
#include "../Dialogs/paneromessage.h"
#include "../Dialogs/paneropopup.h"

#include "panerosettingsarchive.h"
#include "panerowhatsnew.h"
#include "../krusader.h"
#ifdef Q_OS_WIN
#include "../windows/panerorestart.h"
#endif

#include <QCheckBox>
#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLocale>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include <KConfigCore/KSharedConfig>
#include <KI18n/KLocalizedString>
#include <KWidgetsAddons/KMessageBox>

namespace PaneroSettingsTransfer
{
namespace
{
using PaneroSettingsArchive::Item;

const char AppliedMarker[] = "applied";
const char ListStart[] = "<ul style=\"margin-top:0px; margin-bottom:0px; -qt-list-indent:1;\">";
const char FailedMarker[] = "failed";

QString shortPath(QString path)
{
    const QString home = QDir::homePath();
    if (home.size() > 1 && (path == home || path.startsWith(home + QLatin1Char('/'))))
        path.replace(0, home.size(), QStringLiteral("~"));
    return path;
}

QString describe(const QString &archiveName)
{
    const QString file = archiveName.section(QLatin1Char('/'), -1);
    if (archiveName == QLatin1String("config/panerorc"))
        return i18n("Settings");
    if (archiveName == QLatin1String("kxmlgui5/panero/paneroui.rc"))
        return i18n("Toolbar, menus and keyboard shortcuts");
    if (archiveName.startsWith(QLatin1String("kxmlgui5/")))
        return i18n("Toolbar and keyboard shortcuts (%1)", file);
    if (file == QLatin1String("krbookmarks.xml"))
        return i18n("Bookmarks");
    if (file == QLatin1String("useractions.xml"))
        return i18n("User actions");
    return i18n("Other data (%1)", file);
}

QString manifestValue(const QString &manifest, const QString &key)
{
    const QStringList lines = manifest.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (line.startsWith(key + QLatin1String(": ")))
            return line.mid(key.size() + 2).trimmed();
    }
    return QString();
}

QLabel *wrapped(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setTextFormat(Qt::RichText);
    return label;
}

const QString &cloudNote()
{
    static const QString note = i18n("Cloud drives, their accounts and keys and offline copies of cloud files are "
                                     "<b>not</b> part of an export. After an import, add your cloud drives again "
                                     "with the + next to Cloud in the sidebar.");
    return note;
}

} // namespace

bool importSupported()
{
#ifdef Q_OS_WIN
    return true; // (PaneroRestart)
#else
    return QFileInfo(QStringLiteral("/bin/sh")).isExecutable();
#endif
}

QString stageDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/panero/settings-import");
}

void exportSettings(QWidget *parent)
{
    // the settings file on disk is current (changes of this session included)
    KSharedConfig::openConfig()->sync();
    const PaneroSettingsArchive::Locations locations = PaneroSettingsArchive::defaultLocations();
    QVector<Item> items = PaneroSettingsArchive::collect(locations);
    auto lists = PaneroSettingsArchive::Lists::LeaveOut;

    {
        QDialog dialog(parent);
        dialog.setObjectName(QStringLiteral("PaneroExportSettings"));
        dialog.setWindowTitle(i18n("Export Settings"));
        auto *layout = new QVBoxLayout(&dialog);
        QString text = QStringLiteral("<p>%1</p>").arg(i18n("Panero saves these settings in one file. Import it on another "
                                                            "computer or after a new installation (Settings > Import Settings):"));
        text += QLatin1String(ListStart);
        for (const Item &item : qAsConst(items))
            text += QStringLiteral("<li><b>%1</b> &nbsp;%2</li>")
                        .arg(describe(item.archiveName).toHtmlEscaped(), shortPath(item.localPath).toHtmlEscaped());
        if (items.isEmpty())
            text += QStringLiteral("<li>%1</li>").arg(i18n("No settings were saved yet."));
        text += QStringLiteral("</ul><p>%1</p>").arg(cloudNote());
        layout->addWidget(wrapped(text, &dialog));
        auto *recent = new QCheckBox(i18n("Also the lists of &recent folders, files, servers and searches"), &dialog);
        recent->setToolTip(i18n("They show what you did. Leave them out of a file you give to somebody else."));
        layout->addWidget(recent);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
        QPushButton *save = buttons->addButton(i18n("&Export…"), QDialogButtonBox::AcceptRole);
        save->setIcon(QIcon::fromTheme(QStringLiteral("document-export")));
        save->setDefault(true);
        save->setEnabled(!items.isEmpty());
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addWidget(buttons);
        dialog.setMinimumWidth(520);
        if (dialog.exec() != QDialog::Accepted)
            return;
        if (recent->isChecked())
            lists = PaneroSettingsArchive::Lists::Include;
    }

    const QString suggested = QDir::homePath() + QStringLiteral("/panero-settings-%1.tar.gz")
                                                     .arg(QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")));
    QString path = QFileDialog::getSaveFileName(parent, i18n("Export Settings"), suggested,
                                                i18n("Panero settings (*.tar.gz)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QLatin1String(".tar.gz")) && !path.endsWith(QLatin1String(".tgz")))
        path += QStringLiteral(".tar.gz");

    KSharedConfig::openConfig()->sync();
    items = PaneroSettingsArchive::collect(locations);
    QString error;
    if (!PaneroSettingsArchive::writeArchive(path, items, PaneroWhatsNew::currentVersion(), lists, &error)) {
        PaneroMessage::error(parent, error, i18n("Export Settings"));
        return;
    }
    PaneroMessage::information(parent, i18n("Panero's settings were saved to:\n%1", path), i18n("Settings Exported"));
}

void importSettings(QWidget *parent)
{
    if (!importSupported()) {
        PaneroMessage::information(parent, i18n("Importing settings is not available on this system yet."),
                                 i18n("Import Settings"));
        return;
    }
    const QString path = QFileDialog::getOpenFileName(parent, i18n("Import Settings"), QDir::homePath(),
                                                      i18n("Panero settings (*.tar.gz *.tgz)"));
    if (path.isEmpty())
        return;

    const PaneroSettingsArchive::Locations locations = PaneroSettingsArchive::defaultLocations();
    PaneroSettingsArchive::Contents contents;
    QString error;
    if (!PaneroSettingsArchive::readArchive(path, locations, &contents, &error)) {
        PaneroMessage::error(parent,
                           i18n("<p><b>%1</b> cannot be imported.</p><p>%2</p>",
                                QFileInfo(path).fileName().toHtmlEscaped(), error.toHtmlEscaped()),
                           i18n("Import Settings"));
        return;
    }

    {
        QDialog dialog(parent);
        dialog.setObjectName(QStringLiteral("PaneroImportSettings"));
        dialog.setWindowTitle(i18n("Import Settings"));
        auto *layout = new QVBoxLayout(&dialog);
        const QString version = manifestValue(contents.manifest, QStringLiteral("Version"));
        const QDateTime created = QDateTime::fromString(manifestValue(contents.manifest, QStringLiteral("Created")), Qt::ISODate);
        QString from = i18n("These settings from <b>%1</b> replace the current ones:", QFileInfo(path).fileName().toHtmlEscaped());
        if (!version.isEmpty() && created.isValid())
            from = i18n("These settings from <b>%1</b> (Panero %2, %3) replace the current ones:",
                        QFileInfo(path).fileName().toHtmlEscaped(), version.toHtmlEscaped(),
                        QLocale().toString(created, QLocale::ShortFormat));
        QString text = QStringLiteral("<p>%1</p>").arg(from) + QLatin1String(ListStart);
        for (const Item &item : qAsConst(contents.items)) {
            const bool exists = QFileInfo::exists(item.localPath);
            text += QStringLiteral("<li><b>%1</b> &nbsp;%2 - %3</li>")
                        .arg(describe(item.archiveName).toHtmlEscaped(), shortPath(item.localPath).toHtmlEscaped(),
                             exists ? i18n("replaces the current file") : i18n("new"));
        }
        text += QStringLiteral("</ul><p>%1</p><p>%2</p><p>%3</p><p>%4</p>")
                    .arg(i18n("Import only a file you made yourself or trust: user actions and program paths in it can start programs."),
                         i18n("Your current files are kept with the ending <i>.before-import</i> (a second import adds a number). "
                              "Other files are not changed."),
                         cloudNote(),
                         i18n("<b>Panero restarts to import:</b> it closes (your folders and tabs are saved first), "
                              "copies the files into place and starts again."));
        layout->addWidget(wrapped(text, &dialog));
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
        QPushButton *go = buttons->addButton(i18n("&Restart and Import"), QDialogButtonBox::AcceptRole);
        go->setIcon(QIcon::fromTheme(QStringLiteral("document-import")));
        go->setDefault(true);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addWidget(buttons);
        dialog.setMinimumWidth(560);
        if (dialog.exec() != QDialog::Accepted)
            return;
    }

    const QString stage = stageDir();
    QDir(stage).removeRecursively();
    if (!PaneroSettingsArchive::stage(path, contents, stage, &error)) {
        QDir(stage).removeRecursively();
        PaneroMessage::error(parent, error, i18n("Import Settings"));
        return;
    }
    if (!krApp)
        return;

#ifdef Q_OS_WIN
    QVector<QPair<QString, QString>> files;
    for (const Item &item : qAsConst(contents.items))
        files << qMakePair(item.archiveName, item.localPath);
    const QMetaObject::Connection hook = QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [stage, files]() {
        PaneroRestart::startNext(stage, files);
    });
#else
    QStringList args = {QStringLiteral("-c"), QString::fromLatin1(PaneroSettingsArchive::importScript()), QStringLiteral("panero-settings-import"),
                        QString::number(QCoreApplication::applicationPid()), QCoreApplication::applicationFilePath(), stage};
    for (const Item &item : qAsConst(contents.items))
        args << item.archiveName << item.localPath;
    const QMetaObject::Connection hook = QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [args]() {
        QProcess::startDetached(QStringLiteral("/bin/sh"), args);
    });
#endif
    if (!krApp->quit()) {
        // the quit was cancelled (e.g. a running copy): nothing is imported
        QObject::disconnect(hook);
        QDir(stage).removeRecursively();
        PaneroMessage::information(parent, i18n("Panero did not close, so the settings were not imported."),
                                 i18n("Import Settings"));
    }
}

bool reportImportResult(QWidget *mainWindow)
{
    const QDir stage(stageDir());
    const bool applied = stage.exists(QLatin1String(AppliedMarker));
    const bool failed = stage.exists(QLatin1String(FailedMarker));
    if (!applied && !failed)
        return false;
    QStringList notImported;
    QFile list(stage.filePath(QLatin1String(FailedMarker)));
    if (failed && list.open(QIODevice::ReadOnly)) {
        for (const QString &name : QString::fromUtf8(list.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts))
            notImported << describe(name).toHtmlEscaped();
        list.close();
    }
    QDir(stageDir()).removeRecursively();
    const QString heading = applied   ? i18n("Your settings were imported")
        : notImported.isEmpty() ? i18n("Some settings could not be imported")
                                : i18n("Not imported: %1", notImported.join(QStringLiteral(", ")));
    const QString text = applied
        ? i18n("The previous files were kept with the ending <i>.before-import</i>.") + QStringLiteral("<br><br>") + cloudNote()
        : notImported.isEmpty()
        ? i18n("They are as they were before. Check that the disk is not full and that the settings folders can be "
               "written, and import again.")
        : i18n("There you still have your own settings; the others were imported. Check that the disk is not full and "
               "that the settings folders can be written, and import again.");
    QPointer<QWidget> window(mainWindow);
    QTimer::singleShot(800, mainWindow, [window, heading, text, applied]() {
        if (!window)
            return;
        PaneroPopup popup(window, applied ? PaneroPopup::Information : PaneroPopup::Warning, heading, text, Qt::RichText);
        popup.setObjectName(QStringLiteral("PaneroImportResult"));
        popup.setWindowTitle(i18n("Settings Imported"));
        popup.addButton(i18n("Close"), QIcon(), 1, PaneroPopup::Primary);
        popup.run();
    });
    return true;
}
} // namespace PaneroSettingsTransfer

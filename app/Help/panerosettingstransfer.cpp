/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosettingstransfer.h"

#include "panerosettingsarchive.h"
#include "panerowhatsnew.h"
#include "../krusader.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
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

/// the restart step: wait for this process, back up, copy, start Panero again
const char RestartScript[] =
    "pid=$1; exe=$2; stage=$3; shift 3\n"
    "while kill -0 \"$pid\" 2>/dev/null; do sleep 0.2; done\n"
    "failed=0\n"
    "while [ $# -ge 2 ]; do\n"
    "  dir=$(dirname \"$2\")\n"
    "  mkdir -p \"$dir\" || failed=1\n"
    "  if [ -e \"$2\" ] && ! cp -p \"$2\" \"$2.before-import\"; then failed=1; shift 2; continue; fi\n"
    "  cp \"$stage/$1\" \"$2\" || failed=1\n"
    "  shift 2\n"
    "done\n"
    "if [ \"$failed\" = 0 ]; then : > \"$stage/applied\"; else : > \"$stage/failed\"; fi\n"
    "exec \"$exe\"\n";
} // namespace

bool importSupported()
{
#ifdef Q_OS_WIN
    return false;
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

    {
        QDialog dialog(parent);
        dialog.setObjectName(QStringLiteral("PaneroExportSettings"));
        dialog.setWindowTitle(i18n("Export Settings"));
        auto *layout = new QVBoxLayout(&dialog);
        layout->addWidget(wrapped(i18n("Panero saves these settings in one file. Import it on another computer or "
                                       "after a new installation (Settings > Import Settings):"),
                                  &dialog));
        QString list = QStringLiteral("<ul>");
        for (const Item &item : qAsConst(items))
            list += QStringLiteral("<li><b>%1</b> <span style=\"opacity:0.7\">%2</span></li>")
                        .arg(describe(item.archiveName).toHtmlEscaped(), shortPath(item.localPath).toHtmlEscaped());
        if (items.isEmpty())
            list += QStringLiteral("<li>%1</li>").arg(i18n("No settings were saved yet."));
        list += QStringLiteral("</ul>");
        layout->addWidget(wrapped(list, &dialog));
        layout->addWidget(wrapped(cloudNote(), &dialog));
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
        QPushButton *save = buttons->addButton(i18n("&Export..."), QDialogButtonBox::AcceptRole);
        save->setIcon(QIcon::fromTheme(QStringLiteral("document-export")));
        save->setDefault(true);
        save->setEnabled(!items.isEmpty());
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addWidget(buttons);
        dialog.setMinimumWidth(520);
        if (dialog.exec() != QDialog::Accepted)
            return;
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
    if (!PaneroSettingsArchive::writeArchive(path, items, PaneroWhatsNew::currentVersion(), &error)) {
        KMessageBox::error(parent, error, i18n("Export Settings"));
        return;
    }
    KMessageBox::information(parent, i18n("Panero's settings were saved to:\n%1", path), i18n("Settings Exported"));
}

void importSettings(QWidget *parent)
{
    if (!importSupported()) {
        KMessageBox::information(parent, i18n("Importing settings is not available on this system yet."),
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
        KMessageBox::error(parent,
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
        layout->addWidget(wrapped(from, &dialog));
        QString list = QStringLiteral("<ul>");
        for (const Item &item : qAsConst(contents.items)) {
            const bool exists = QFileInfo::exists(item.localPath);
            list += QStringLiteral("<li><b>%1</b> <span style=\"opacity:0.7\">%2</span> - %3</li>")
                        .arg(describe(item.archiveName).toHtmlEscaped(), shortPath(item.localPath).toHtmlEscaped(),
                             exists ? i18n("replaces the current file") : i18n("new"));
        }
        list += QStringLiteral("</ul>");
        layout->addWidget(wrapped(list, &dialog));
        layout->addWidget(wrapped(i18n("Your current files are kept with the ending <i>.before-import</i>. "
                                       "Other files are not changed."),
                                  &dialog));
        layout->addWidget(wrapped(cloudNote(), &dialog));
        layout->addWidget(wrapped(i18n("<b>Panero restarts to import:</b> it closes (your folders and tabs are "
                                       "saved first), copies the files into place and starts again."),
                                  &dialog));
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
        KMessageBox::error(parent, error, i18n("Import Settings"));
        return;
    }
    if (!krApp)
        return;

    QStringList args = {QStringLiteral("-c"), QString::fromLatin1(RestartScript), QStringLiteral("panero-settings-import"),
                        QString::number(QCoreApplication::applicationPid()), QCoreApplication::applicationFilePath(), stage};
    for (const Item &item : qAsConst(contents.items))
        args << item.archiveName << item.localPath;
    const QMetaObject::Connection hook = QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [args]() {
        QProcess::startDetached(QStringLiteral("/bin/sh"), args);
    });
    krApp->quit();
    if (krApp->isVisible()) {
        // the quit was cancelled (e.g. a running copy): nothing is imported
        QObject::disconnect(hook);
        QDir(stage).removeRecursively();
        KMessageBox::information(parent, i18n("Panero did not close, so the settings were not imported."),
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
    QDir(stageDir()).removeRecursively();
    const QString text = applied
        ? i18n("<p><b>Your settings were imported.</b></p>"
               "<p>The previous files were kept with the ending <i>.before-import</i>.</p><p>%1</p>", cloudNote())
        : i18n("<p><b>Some settings could not be imported.</b></p>"
               "<p>Panero started with the files it could copy. Check that the settings folders can be written "
               "and import again.</p>");
    QPointer<QWidget> window(mainWindow);
    QTimer::singleShot(800, mainWindow, [window, text, applied]() {
        if (!window)
            return;
        auto *box = new QMessageBox(applied ? QMessageBox::Information : QMessageBox::Warning, i18n("Settings Imported"),
                                    text, QMessageBox::Ok, window);
        box->setObjectName(QStringLiteral("PaneroImportResult"));
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setTextFormat(Qt::RichText);
        box->setModal(false);
        box->show();
    });
    return true;
}
} // namespace PaneroSettingsTransfer

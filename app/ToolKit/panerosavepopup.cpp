/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosavepopup.h"
#include "../panerowording.h"

#include "panerofilechooser.h"
#include "panerotoolicons.h"

#include "../Dialogs/paneropopup.h"
#include "../Dialogs/paneropopupparts.h"
#include "../FileSystem/paneroslowpaths.h"
#include "paneroaccess.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPointer>
#include <QPushButton>
#include <QStandardPaths>
#include <QTimer>

namespace
{
const int OtherRole = Qt::UserRole + 1;
const int OtherResult = 3;

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

void trace(const QString &text)
{
    if (tracing())
        qInfo("ui: save popup %s", qPrintable(text));
}

QString folderName(const QString &path)
{
    const QString name = QDir(path).dirName();
    return name.isEmpty() ? path : name;
}

QString centreOf(const QWidget *widget)
{
    const QPoint centre = widget->mapToGlobal(widget->rect().center());
    return QStringLiteral("%1,%2").arg(centre.x()).arg(centre.y());
}

/// The typed name without a typed suffix ("report.pdf" is "report").
QString cleanName(const QString &text, const QString &suffix)
{
    QString name = text.trimmed();
    if (!suffix.isEmpty() && name.endsWith(QLatin1Char('.') + suffix, Qt::CaseInsensitive))
        name.chop(suffix.size() + 1);
    return name.trimmed();
}

/// ".pdf", or nothing for a file without an extension.
QString dotted(const QString &suffix)
{
    return suffix.isEmpty() ? QString() : QLatin1Char('.') + suffix;
}

/// A folder the GUI thread may look at (not a phone or a cloud drive, D-018).
bool usableFolder(const QString &path)
{
    return !path.isEmpty() && (PaneroSlowPaths::isSlowPath(path) || QFileInfo(path).isDir());
}

void finish(const std::function<void(const PaneroSavePopup::Result &)> &done, const PaneroSavePopup::Result &result)
{
    trace(result.files.isEmpty() ? QStringLiteral("canceled") : QStringLiteral("chosen %1").arg(result.files.join(QLatin1Char('|'))));
    // always after ask() returned, whichever way it went
    QTimer::singleShot(0, qApp, [done, result]() {
        done(result);
    });
}

void chooseOther(QMainWindow *window, const PaneroSavePopup::Request &request, const std::function<void(const PaneroSavePopup::Result &)> &done);
}

QStringList PaneroSavePopup::plannedNames(const QString &folder, const QString &name, const QString &suffix, int count)
{
    const QDir dir(folder);
    QStringList files;
    if (count == 1)
        files << dir.filePath(name + dotted(suffix));
    for (int n = 1; count > 1 && n <= count; ++n)
        files << dir.filePath(QStringLiteral("%1 %2%3").arg(name).arg(n).arg(dotted(suffix)));
    return files;
}

QString PaneroSavePopup::freeName(const QString &folder, const QString &name, const QString &suffix)
{
    const QDir dir(folder);
    QString file = name + dotted(suffix);
    for (int n = 2; PaneroNewFiles::taken(dir.filePath(file)); ++n)
        file = QStringLiteral("%1 (%2)%3").arg(name).arg(n).arg(dotted(suffix));
    return dir.filePath(file);
}

std::function<void()> PaneroSavePopup::undoOf(const PaneroNewFiles::Placed &placed)
{
    return [placed]() {
        PaneroNewFiles::takeBack(placed, [placed](const QString &error) {
            if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
                qInfo("ui: new files undone %d restored=%d %s", int(placed.files.size()), int(placed.replaced.size()),
                      qPrintable(QString(error).replace(QLatin1Char('\n'), QLatin1Char(' '))));
            if (error.isEmpty())
                return;
            PaneroPopup popup(QApplication::activeWindow(), PaneroPopup::Error, i18n("Not everything could be undone"), error);
            popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
            popup.run();
        });
    };
}

void PaneroSavePopup::ask(QMainWindow *window, const Request &request, const std::function<void(const Result &)> &done)
{
    if (!window) {
        finish(done, Result());
        return;
    }
    KConfigGroup settings(KSharedConfig::openConfig(), request.settingsGroup.isEmpty() ? QStringLiteral("Panero Save") : request.settingsGroup);
    const QString last = settings.readEntry("Save Folder", QString());
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);

    PaneroFieldPopup popup(window, request.title, QString(), PaneroToolIcons::icon(QStringLiteral("document-save")));
    popup.setObjectName(QStringLiteral("paneroSavePopup"));
    popup.field()->setText(request.name);
    popup.field()->setAccessibleName(i18n("Name"));

    // Save in: the folders to choose from, then Other Folder…
    auto *folders = new QComboBox(&popup);
    folders->setObjectName(QStringLiteral("paneroSaveFolder"));
    folders->setAccessibleName(i18n("Save in"));
    PaneroPopupParts::styleField(folders);
    const auto add = [folders](const QString &path, const QString &label) {
        const QString clean = QDir::cleanPath(path);
        if (path.isEmpty() || folders->findData(clean) >= 0 || !usableFolder(clean))
            return;
        folders->addItem(QIcon::fromTheme(QStringLiteral("folder")), label, clean);
        folders->setItemData(folders->count() - 1, clean, Qt::ToolTipRole);
    };
    if (!request.startFolder.isEmpty() && request.startFolder != request.fileFolder)
        add(request.startFolder, folderName(request.startFolder));
    if (!request.fileFolder.isEmpty())
        add(request.fileFolder, i18nc("@item folder, %1 its name", "%1 (the file's folder)", folderName(request.fileFolder)));
    if (request.pictures)
        add(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), i18nc("@item folder", "Pictures"));
    else
        add(documents, i18nc("@item folder", "Documents"));
    add(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), i18nc("@item folder", "Desktop"));
    if (!last.isEmpty())
        add(last, i18nc("@item folder, %1 its name", "%1 (used last)", folderName(last)));
    add(QDir::homePath(), i18nc("@item folder", "Home"));
    folders->insertSeparator(folders->count());
    folders->addItem(PaneroToolIcons::icon(QStringLiteral("document-open")), i18nc("@item folder", "Other Folder…"));
    folders->setItemData(folders->count() - 1, true, OtherRole);
    QString first = request.startFolder;
    if (folders->findData(QDir::cleanPath(first)) < 0)
        first = request.fileFolder;
    if (folders->findData(QDir::cleanPath(first)) < 0)
        first = last;
    const int start = folders->findData(QDir::cleanPath(first));
    folders->setCurrentIndex(start >= 0 ? start : 0);
    // the format, when there is a choice (Photos' Save a Copy)
    QComboBox *formats = nullptr;
    QList<QPair<QString, QWidget *>> rows{qMakePair(i18n("Save in:"), static_cast<QWidget *>(folders))};
    if (request.formats.size() > 1) {
        formats = new QComboBox(&popup);
        formats->setObjectName(QStringLiteral("paneroSaveFormat"));
        formats->setAccessibleName(i18n("Format"));
        PaneroPopupParts::styleField(formats);
        for (const Request::Format &format : request.formats)
            formats->addItem(format.label, format.suffix);
        formats->setCurrentIndex(qMax(0, formats->findData(request.suffix)));
        rows.append(qMakePair(i18n("Format:"), static_cast<QWidget *>(formats)));
    }
    popup.addContent(PaneroPopupParts::form(&popup, rows));

    const auto folder = [folders]() {
        return folders->currentData().toString();
    };
    const auto suffix = [formats, request]() {
        return formats ? formats->currentData().toString() : request.suffix;
    };
    if (formats) {
        QPointer<PaneroFieldPopup> watched(&popup);
        QObject::connect(formats, QOverload<int>::of(&QComboBox::currentIndexChanged), &popup, [watched]() {
            if (watched)
                watched->update();
        });
    }
    popup.setCheck([](const QString &text) {
        return PaneroPopupParts::nameProblem(text, false, false);
    });
    popup.setHint([request, folder, suffix](const QString &text) {
        const QString name = cleanName(text, suffix());
        if (name.isEmpty())
            return QString();
        if (request.folder) {
            const QFileInfo target(QDir(folder()).filePath(name));
            const QString into = target.isDir() ? i18nc("@info into a folder already there", "into the folder %1 (already there)", name)
                                                : i18nc("@info into a new folder", "into a new folder %1", name);
            return request.what.isEmpty() ? into : i18nc("@info what is saved → where", "%1 → %2", request.what, into);
        }
        QStringList names;
        for (const QString &file : plannedNames(folder(), name, suffix(), request.count))
            names << QFileInfo(file).fileName();
        const QString list = names.size() > 3 ? i18nc("@info first … last file name", "%1 … %2", names.first(), names.last()) : names.join(QStringLiteral(", "));
        return request.what.isEmpty() ? list : i18nc("@info what is saved → file names", "%1 → %2", request.what, list);
    });
    QPushButton *verb = popup.setVerb(request.action.isEmpty() ? i18n("Save") : request.action, PaneroToolIcons::icon(QStringLiteral("document-save")));
    QPointer<PaneroFieldPopup> guard(&popup);
    QObject::connect(folders, QOverload<int>::of(&QComboBox::activated), &popup, [folders, guard](int index) {
        if (folders->itemData(index, OtherRole).toBool()) {
            if (guard)
                guard->done(OtherResult);
            return;
        }
        if (guard)
            guard->update();
    });
    popup.field()->selectAll();
    trace(QStringLiteral("open title=%1 name=%2 folder=%3").arg(request.title, request.name, folder()));
    if (tracing()) {
        QTimer::singleShot(400, &popup, [guard, folders, verb]() {
            if (guard && guard->isVisible())
                trace(QStringLiteral("geometry name=%1 folder=%2 verb=%3").arg(centreOf(guard->field()), centreOf(folders), centreOf(verb)));
        });
    }
    const int answer = popup.run();
    const QString typed = popup.field()->text();
    const QString chosen = folder();
    const QString chosenSuffix = suffix();
    Request again = request;
    again.name = cleanName(typed, chosenSuffix).isEmpty() ? request.name : cleanName(typed, chosenSuffix);
    again.startFolder = chosen;
    again.suffix = chosenSuffix;

    if (answer == OtherResult) {
        chooseOther(window, again, done);
        return;
    }
    if (answer != 1) {
        finish(done, Result());
        return;
    }

    Result result;
    result.folder = chosen;
    result.suffix = chosenSuffix;
    result.files = request.folder ? QStringList{QDir(chosen).filePath(cleanName(typed, chosenSuffix))}
                                  : plannedNames(chosen, cleanName(typed, chosenSuffix), chosenSuffix, request.count);
    result.keepExisting = PaneroSlowPaths::isSlowPath(chosen) || request.folder;
    if (request.folder && !PaneroSlowPaths::isSlowPath(chosen)) {
        const QFileInfo info(chosen);
        const QFileInfo target(result.files.first());
        const QString problem = !info.isDir() || !PaneroAccess::mayAdd(chosen) ? i18n("Panero cannot save in “%1”", folderName(chosen))
            : target.exists() && !target.isDir()                    ? i18n("“%1” is a file", target.fileName())
            : target.isDir() && !PaneroAccess::mayAdd(target.filePath())                ? i18n("Panero cannot save in “%1”", target.fileName())
                                                                    : QString();
        if (!problem.isEmpty()) {
            PaneroPopup error(window, PaneroPopup::Error, problem, i18n("Choose another folder or name."));
            error.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
            error.run();
            ask(window, again, done);
            return;
        }
    }
    if (!result.keepExisting) {
        const QFileInfo info(chosen);
        if (!info.isDir() || !PaneroAccess::mayAdd(chosen)) {
            PaneroPopup problem(window, PaneroPopup::Error, i18n("Panero cannot save in “%1”", folderName(chosen)), i18n("Choose another folder."));
            problem.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
            problem.run();
            ask(window, again, done);
            return;
        }
        QStringList existing;
        for (const QString &file : qAsConst(result.files)) {
            if (PaneroNewFiles::taken(file))
                existing << QFileInfo(file).fileName();
        }
        if (!existing.isEmpty()) {
            trace(QStringLiteral("replace asked %1").arg(existing.join(QLatin1Char('|'))));
            const QString heading = existing.size() == 1
                ? i18n("Replace “%1”?", existing.first())
                : i18np("Replace one file?", "Replace %1 files?", existing.size());
            PaneroPopup replace(window, PaneroPopup::Warning, heading,
                                PANERO_TEXT(i18n("A file of this name is already in “%1”. Replacing it puts the old one in the Trash.", folderName(chosen)), i18n("A file of this name is already in “%1”. Replacing it puts the old one in the Recycle Bin.", folderName(chosen))));
            if (existing.size() > 1)
                replace.setItems(existing);
            replace.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
            replace.addButton(i18n("&Replace"), QIcon(), 1, PaneroPopup::Primary);
            replace.setDefaultResult(2);
            if (replace.run() != 1) {
                ask(window, again, done);
                return;
            }
            for (const QString &file : qAsConst(result.files)) {
                if (PaneroNewFiles::taken(file))
                    result.replaced << file;
            }
        }
    }
    settings.writeEntry("Save Folder", chosen);
    settings.sync();
    finish(done, result);
}

namespace
{
void chooseOther(QMainWindow *window, const PaneroSavePopup::Request &request, const std::function<void(const PaneroSavePopup::Result &)> &done)
{
    PaneroFileChooser::Request choose;
    choose.kind = PaneroFileChooser::Kind::Folder;
    choose.title = i18n("Save In");
    choose.action = i18n("Choose");
    choose.writes = true;
    choose.startFolder = request.startFolder;
    choose.settingsGroup = request.settingsGroup;
    QPointer<QMainWindow> guard(window);
    PaneroFileChooser::choose(window, choose, [guard, request, done](const QStringList &paths) {
        if (!guard) {
            finish(done, PaneroSavePopup::Result());
            return;
        }
        PaneroSavePopup::Request again = request;
        if (!paths.isEmpty())
            again.startFolder = paths.first();
        PaneroSavePopup::ask(guard, again, done);
    });
}
}

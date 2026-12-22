/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosendmail.h"

#include "Dialogs/paneropopup.h"
#include "ImageViewer/paneroconvert.h"
#include "ImageViewer/paneroimagesaver.h"
#include "ImageViewer/paneroimageviewer.h"
#include "JobMan/paneroactivity.h"
#include "paneroviewercontroller.h"

#include <KApplicationTrader>
#include <KFormat>
#include <KLocalizedString>
#include <KService>

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QtConcurrentRun>

#include <atomic>
#include <memory>

namespace
{
const qint64 MB = 1024 * 1024;
const qint64 ShrinkAbove = 10 * MB; ///< TOOLS-SPEC §5.6
const qint64 WarnAbove = 20 * MB; ///< what many mail services refuse

bool tracing()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}

void trace(const QString &text)
{
    if (tracing())
        qInfo("ui: mail %s", qPrintable(text));
}

QString sizeText(qint64 bytes)
{
    return KFormat().formatByteSize(double(bytes), 1);
}

/// Panero's folder for the smaller copies; older copies (two days) go.
QString copiesFolder()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/panero/e-mail");
    QDir all(base);
    const QDateTime old = QDateTime::currentDateTime().addDays(-2);
    for (const QFileInfo &folder : all.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        // only Panero's own: named by the time they were made
        if (folder.fileName().size() == 19 && folder.lastModified() < old)
            QDir(folder.absoluteFilePath()).removeRecursively();
    }
    const QString folder = all.filePath(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz")));
    QDir().mkpath(folder);
    QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    return folder;
}

bool isPhoto(const QString &path)
{
    return PaneroImageViewer::supportsPath(path);
}

/// The attachments go to the mail program; it reads them when the e-mail is written.
void launch(QWidget *window, const QStringList &files)
{
    const QString program = QStandardPaths::findExecutable(QStringLiteral("xdg-email"));
    if (program.isEmpty()) {
        PaneroPopup popup(window, PaneroPopup::Error, i18n("The files cannot be handed to the mail program"),
                          i18n("The program xdg-email (the package xdg-utils) is missing."));
        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
        popup.run();
        return;
    }
    QStringList arguments;
    QStringList names;
    for (const QString &file : files) {
        arguments << QStringLiteral("--attach") << file;
        names << QFileInfo(file).fileName();
    }
    const QString subject = names.size() <= 3 ? names.join(QStringLiteral(", ")) : i18np("1 file", "%1 files", names.size());
    arguments = QStringList{QStringLiteral("--subject"), subject} + arguments;
    trace(QStringLiteral("send %1").arg(names.join(QLatin1Char('|'))));
    if (!QProcess::startDetached(program, arguments)) {
        PaneroPopup popup(window, PaneroPopup::Error, i18n("The mail program could not be started"));
        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
        popup.run();
    }
}

/// No mail program here takes attachments: show the files marked, to attach them by hand.
void noMailer(QWidget *window, const QStringList &files)
{
    trace(QStringLiteral("no mailer"));
    PaneroPopup popup(window, PaneroPopup::Information, i18n("No mail program here can attach files"),
                      i18n("Panero gives files to a mail program such as Thunderbird or Evolution. With a web mail, attach them yourself: "
                           "Panero can show them in their folder, marked."));
    popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
    popup.addButton(i18n("&Show the Files"), QIcon(), 1, PaneroPopup::Primary);
    if (popup.run() != 1)
        return;
    QSet<QString> marks;
    const QString folder = QFileInfo(files.first()).absolutePath();
    for (const QString &file : files) {
        if (QFileInfo(file).absolutePath() == folder)
            marks << file;
    }
    trace(QStringLiteral("show %1 marked in %2").arg(marks.size()).arg(folder));
    PaneroViewerController::reveal(files.first(), marks);
}

struct Copies {
    QStringList written;
    QStringList refused;
};

/// Smaller copies of the photos among @p files (the others as they are), then on.
void sendSmaller(QWidget *window, const QStringList &files, const std::function<void(const QStringList &)> &done)
{
    const QString folder = copiesFolder();
    const QString key = QStringLiteral("mail:") + QFileInfo(folder).fileName();
    auto cancelled = std::make_shared<std::atomic<bool>>(false);
    auto *watcher = new QFutureWatcher<Copies>;
    PaneroActivityTransfer transfer;
    transfer.key = key;
    transfer.name = i18n("Making smaller copies for e-mail");
    transfer.source = QStringLiteral("files");
    transfer.percent = -1;
    transfer.cancel = [cancelled]() {
        *cancelled = true;
    };
    PaneroActivity::self()->setTransfer(transfer);
    QPointer<QWidget> owner(window);
    QObject::connect(watcher, &QFutureWatcher<Copies>::finished, watcher, [watcher, key, cancelled, owner, files, done]() {
        const Copies copies = watcher->result();
        watcher->deleteLater();
        PaneroActivity::self()->removeTransfer(key);
        if (*cancelled) {
            trace(QStringLiteral("copies stopped"));
            return;
        }
        trace(QStringLiteral("copies %1 refused %2").arg(copies.written.size()).arg(copies.refused.size()));
        if (!copies.refused.isEmpty()) {
            PaneroPopup popup(owner, PaneroPopup::Warning, i18n("Some photos could not be made smaller"),
                              i18n("They are sent as they are."));
            popup.setItems(copies.refused);
            popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
            popup.addButton(i18n("Send"), QIcon(), 1, PaneroPopup::Primary);
            if (popup.run() != 1)
                return;
        }
        done(copies.written);
    });
    watcher->setFuture(QtConcurrent::run([files, folder, cancelled]() {
        Copies copies;
        PaneroConvert::Settings settings;
        settings.format = PaneroConvert::Format::Jpeg;
        settings.size = PaneroConvert::Size::Email;
        settings.quality = 85;
        settings.removeLocation = true;
        QSet<QString> used;
        for (const QString &file : files) {
            if (*cancelled)
                break;
            if (!isPhoto(file)) {
                copies.written << file;
                continue;
            }
            // the photo's own name, as a JPEG; the same name twice gets "-2"
            const QString base = QFileInfo(file).completeBaseName();
            QString name = base + QStringLiteral(".jpg");
            for (int n = 2; used.contains(name.toLower()); ++n)
                name = QStringLiteral("%1-%2.jpg").arg(base).arg(n);
            used << name.toLower();
            const auto source = PaneroImageSave::inspect(file, false);
            PaneroImageSave::Options options;
            options.path = QDir(folder).filePath(name);
            options.format = "jpeg";
            options.quality = settings.quality;
            options.keepMetadata = true;
            options.removeLocation = true;
            options.resize = [settings](const QSize &size) {
                return PaneroConvert::outputSize(settings, size);
            };
            const auto saved = source.path.isEmpty() ? PaneroImageSave::Result() : PaneroImageSave::save(source, options, PaneroEditRecipe(), false);
            if (source.path.isEmpty() || !saved.error.isEmpty()) {
                copies.refused << QFileInfo(file).fileName();
                copies.written << file; // sent as it is
            } else {
                copies.written << saved.path;
            }
        }
        return copies;
    }));
}
}

namespace PaneroSendMail
{
bool takesAttachments(const QString &program)
{
    const QString name = program.toLower();
    for (const char *known : {"thunderbird", "betterbird", "evolution", "kmail", "claws-mail", "sylpheed", "seamonkey"}) {
        if (name.contains(QLatin1String(known)))
            return true;
    }
    return false;
}

QString attachingMailer()
{
    const KService::Ptr mailer = KApplicationTrader::preferredService(QStringLiteral("x-scheme-handler/mailto"));
    if (!mailer)
        return QString();
    return takesAttachments(mailer->desktopEntryName() + QLatin1Char(' ') + mailer->exec()) ? mailer->name() : QString();
}

void send(QWidget *window, const QStringList &paths)
{
    QStringList files;
    int folders = 0;
    qint64 total = 0;
    qint64 photoBytes = 0;
    int photos = 0;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (info.isDir()) {
            ++folders;
        } else if (info.isFile()) {
            files << info.absoluteFilePath();
            total += info.size();
            if (isPhoto(info.absoluteFilePath())) {
                ++photos;
                photoBytes += info.size();
            }
        }
    }
    const QString mailer = attachingMailer();
    trace(QStringLiteral("files=%1 folders=%2 total=%3 photos=%4 mailer=%5").arg(files.size()).arg(folders).arg(total).arg(photos).arg(mailer));
    if (files.isEmpty()) {
        PaneroPopup popup(window, PaneroPopup::Information, i18n("Folders cannot be attached to an e-mail"),
                          i18n("Pack them into one file first (Compress…), then send that."));
        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
        popup.run();
        return;
    }
    if (mailer.isEmpty()) {
        noMailer(window, files);
        return;
    }
    if (folders > 0) {
        PaneroPopup popup(window, PaneroPopup::Question, i18np("1 folder cannot be attached", "%1 folders cannot be attached", folders),
                          i18n("Send the files without them? To send a folder, pack it first (Compress…)."));
        popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        popup.addButton(i18n("&Send the Files"), QIcon(), 1, PaneroPopup::Primary);
        if (popup.run() != 1)
            return;
    }
    if (photos > 0 && total > ShrinkAbove) {
        // TOOLS-SPEC §5.6: photos made smaller first, with the choice shown
        trace(QStringLiteral("ask smaller"));
        PaneroPopup popup(window, PaneroPopup::Question, i18n("The files are %1 together", sizeText(total)),
                          i18np("Many mail services refuse e-mails over 20 MB. Panero can send a smaller copy of the photo (1600 pixels on "
                                "the long side, without the place where it was taken); the photo itself stays as it is.",
                                "Many mail services refuse e-mails over 20 MB. Panero can send smaller copies of the %1 photos (1600 pixels on "
                                "the long side, without the place where they were taken); the photos themselves stay as they are.",
                                photos));
        popup.addButton(i18n("Cancel"), QIcon(), 3, PaneroPopup::Cancel);
        popup.addButton(i18n("Send &as They Are"), QIcon(), 2, PaneroPopup::Secondary);
        popup.addButton(i18n("Send &Smaller Copies"), QIcon(), 1, PaneroPopup::Primary);
        const int answer = popup.run();
        if (answer == 3)
            return;
        if (answer == 1) {
            QPointer<QWidget> owner(window);
            sendSmaller(window, files, [owner](const QStringList &smaller) {
                launch(owner, smaller);
            });
            return;
        }
    } else if (total > WarnAbove) {
        // a video, an archive: too large for many mail services
        trace(QStringLiteral("warn size"));
        PaneroPopup popup(window, PaneroPopup::Warning, i18n("The files are %1 together", sizeText(total)),
                          i18n("Many mail services refuse e-mails over 20 MB, so it may not arrive. A link from a cloud drive is a way "
                               "to share large files."));
        popup.addButton(i18n("Cancel"), QIcon(), 2, PaneroPopup::Cancel);
        popup.addButton(i18n("Send Anyway"), QIcon(), 1, PaneroPopup::Primary);
        if (popup.run() != 1)
            return;
    }
    launch(window, files);
}
}

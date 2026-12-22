/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosendmail.h"
#ifndef Q_OS_WIN
#include "panerodefaultprograms.h"
#endif
#include "panerosendmailcommand.h"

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

#include <QApplication>
#include <QCheckBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusUnixFileDescriptor>
#include <QDateTime>
#include <QElapsedTimer>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QtConcurrentRun>

#include <algorithm>
#ifndef Q_OS_WIN
#include <fcntl.h>
#include <unistd.h>
#endif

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

using PaneroSendMailCommand::Kind;
using PaneroSendMailCommand::Mailer;

const QString MailtoType = QStringLiteral("x-scheme-handler/mailto");

Mailer mailerOf(const KService::Ptr &service)
{
    if (!service)
        return Mailer();
    return PaneroSendMailCommand::mailer(service->name(), service->storageId(), service->exec(),
                                         service->property(QStringLiteral("X-Flatpak"), QMetaType::QString).toString());
}

/// The desktop's mail program (the mailto: handler; kind None when it takes no
/// attachments) and the other installed ones that take them.
Mailer desktopMailer(QList<Mailer> *others = nullptr)
{
    const KService::List services = KApplicationTrader::queryByMimeType(MailtoType);
    const KService::Ptr preferred = KApplicationTrader::preferredService(MailtoType);
    const Mailer first = mailerOf(preferred);
    if (others) {
        for (const KService::Ptr &service : services) {
            const Mailer m = mailerOf(service);
            if (m.kind != Kind::None && m.desktopId != first.desktopId)
                *others << m;
        }
    }
    return first;
}

/// The files as the Flatpak @p appId sees them (it sees only some folders; the Flatpak
/// Thunderbird only Downloads): through the desktop's document portal, read-only. A
/// file the Flatpak can read anyway keeps its path. Empty when the portal refused.
/// Blocks (the portal looks at the files): call it in a worker.
QStringList forFlatpak(const QString &appId, const QStringList &files)
{
#ifdef Q_OS_WIN
    Q_UNUSED(appId)
    return files;
#else
    const QString service = QStringLiteral("org.freedesktop.portal.Documents");
    const QString path = QStringLiteral("/org/freedesktop/portal/documents");
    QDBusConnection bus = QDBusConnection::sessionBus();
    qDBusRegisterMetaType<QList<QDBusUnixFileDescriptor>>();
    QList<QDBusUnixFileDescriptor> fds;
    for (const QString &file : files) {
        // O_PATH: a handle to the file without reading it
        const int fd = ::open(QFile::encodeName(file).constData(), O_PATH | O_CLOEXEC);
        if (fd < 0)
            return {};
        fds << QDBusUnixFileDescriptor(fd); // dup()s it
        ::close(fd);
    }
    QDBusMessage add = QDBusMessage::createMethodCall(service, path, service, QStringLiteral("AddFull"));
    // 1: the same entry for a file added before; 4: only for files the Flatpak cannot read
    add << QVariant::fromValue(fds) << uint(1 | 4) << appId << QStringList{QStringLiteral("read")};
    const QDBusMessage reply = bus.call(add, QDBus::Block, 30000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 2) {
        trace(QStringLiteral("portal refused: %1").arg(reply.errorMessage()));
        return {};
    }
    const QStringList ids = qdbus_cast<QStringList>(reply.arguments().at(0));
    const QVariantMap extra = qdbus_cast<QVariantMap>(reply.arguments().at(1));
    QByteArray mount = extra.value(QStringLiteral("mountpoint")).toByteArray();
    if (mount.isEmpty()) {
        const QDBusMessage point = bus.call(QDBusMessage::createMethodCall(service, path, service, QStringLiteral("GetMountPoint")), QDBus::Block, 5000);
        if (point.type() == QDBusMessage::ReplyMessage && !point.arguments().isEmpty())
            mount = point.arguments().constFirst().toByteArray();
    }
    while (mount.endsWith('\0'))
        mount.chop(1);
    if (ids.size() != files.size() || mount.isEmpty())
        return {};
    QStringList seen;
    for (int i = 0; i < files.size(); ++i)
        seen << (ids.at(i).isEmpty() ? files.at(i) : QFile::decodeName(mount) + QLatin1Char('/') + ids.at(i) + QLatin1Char('/') + QFileInfo(files.at(i)).fileName());
    return seen;
#endif
}

void launch(QWidget *window, const QStringList &files, const Mailer &mailer);

/// The mail program ended at once with an error: say so, and offer the other mail
/// programs installed (Evolution breaks off at its start with some graphics drivers).
void startFailed(QWidget *window, const QStringList &files, const Mailer &failed, const QString &why)
{
    trace(QStringLiteral("failed %1 (%2)").arg(failed.desktopId, why));
    QList<Mailer> others;
    const Mailer desktop = desktopMailer(&others);
    others.erase(std::remove_if(others.begin(), others.end(), [&failed](const Mailer &m) { return m.desktopId == failed.desktopId; }), others.end());
    const QString text = others.isEmpty()
        ? i18n("It ended at once with an error, so no e-mail opened. Another mail program (Thunderbird, Evolution) can be "
               "installed, or the files attached by hand.")
        : i18n("It ended at once with an error, so no e-mail opened. %1 is installed too.", others.constFirst().name);
    PaneroPopup popup(window, PaneroPopup::Warning, i18n("%1 did not start", failed.name), text);
    // only when the one that failed is the desktop's own (not one chosen from a popup)
    QCheckBox *always = nullptr;
    if (!others.isEmpty() && desktop.desktopId == failed.desktopId) {
        always = popup.addCheckBox(i18n("Use %1 for e-mail from now on, in every program", others.constFirst().name));
        always->setChecked(true);
    }
    popup.addButton(i18n("Close"), QIcon(), 3, PaneroPopup::Cancel);
    popup.addButton(i18n("&Show the Files"), QIcon(), 2, others.isEmpty() ? PaneroPopup::Primary : PaneroPopup::Secondary);
    if (!others.isEmpty())
        popup.addButton(i18n("Send with %1", others.constFirst().name), QIcon(), 1, PaneroPopup::Primary);
    const int answer = popup.run();
    if (answer == 2) {
        QSet<QString> marks;
        const QString folder = QFileInfo(files.first()).absolutePath();
        for (const QString &file : files) {
            if (QFileInfo(file).absolutePath() == folder)
                marks << file;
        }
        PaneroViewerController::reveal(files.first(), marks);
        return;
    }
    if (answer != 1)
        return;
    const Mailer next = others.constFirst();
#ifndef Q_OS_WIN
    if (always && always->isChecked()) {
        // the desktop's default mail program, as its settings set it (mimeapps.list)
        QMap<QString, QString> previous;
        const QString file = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/mimeapps.list");
        const bool saved = PaneroDefaultPrograms::apply(file, next.desktopId, {MailtoType}, true, &previous);
        trace(QStringLiteral("default mailer %1 saved=%2").arg(next.desktopId).arg(saved));
    }
#endif
    launch(window, files, next);
}

/// Starts the mail program and watches its first seconds: a program that ends at once
/// with an error or a crash opened no e-mail, and the user hears of it.
void start(QWidget *window, const QStringList &files, const Mailer &mailer, const QStringList &command)
{
    trace(QStringLiteral("start %1").arg(command.join(QLatin1Char('|'))));
    // no parent: when Panero ends, the mail program goes on (deleting a running
    // QProcess would stop it); deleted when the program ends while Panero runs
    auto *process = new QProcess;
    process->setProgram(command.first());
    process->setArguments(command.mid(1));
    process->setProcessChannelMode(QProcess::ForwardedChannels);
    process->setStandardInputFile(QProcess::nullDevice());
    QElapsedTimer started;
    started.start();
    QPointer<QWidget> owner(window);
    auto reported = std::make_shared<bool>(false);
    const auto failedNow = [owner, files, mailer, reported](const QString &why) {
        if (*reported)
            return;
        *reported = true;
        // after the slot: a popup's event loop must not run inside QProcess's signal
        QTimer::singleShot(0, qApp, [owner, files, mailer, why]() {
            startFailed(owner, files, mailer, why);
        });
    };
    QObject::connect(process, &QProcess::errorOccurred, qApp, [process, failedNow](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        failedNow(process->errorString());
        process->deleteLater();
    });
    QObject::connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), qApp,
                     [process, started, failedNow](int code, QProcess::ExitStatus status) {
                         process->deleteLater();
                         const bool soon = started.elapsed() < 8000;
                         trace(QStringLiteral("mailer ended code=%1 crash=%2 after=%3ms").arg(code).arg(status == QProcess::CrashExit).arg(started.elapsed()));
                         // a program already running takes the e-mail and the new one ends with 0
                         if (soon && (status == QProcess::CrashExit || code != 0))
                             failedNow(status == QProcess::CrashExit ? QStringLiteral("crash") : QStringLiteral("exit %1").arg(code));
                     });
    process->start();
}

/// The attachments go to the mail program; it reads them when the e-mail is written.
void launch(QWidget *window, const QStringList &files, const Mailer &mailer)
{
    QStringList names;
    for (const QString &file : files)
        names << QFileInfo(file).fileName();
    const QString subject = names.size() <= 3 ? names.join(QStringLiteral(", ")) : i18np("1 file", "%1 files", names.size());
    trace(QStringLiteral("send %1 with %2").arg(names.join(QLatin1Char('|')), mailer.desktopId));
    if (mailer.flatpak.isEmpty()) {
        start(window, files, mailer, PaneroSendMailCommand::compose(mailer, subject, files));
        return;
    }
    // a Flatpak sees the files through the document portal (the portal looks at them: a worker)
    QPointer<QWidget> owner(window);
    auto *watcher = new QFutureWatcher<QStringList>;
    QObject::connect(watcher, &QFutureWatcher<QStringList>::finished, qApp, [watcher, owner, files, mailer, subject]() {
        const QStringList seen = watcher->result();
        watcher->deleteLater();
        if (seen.isEmpty()) {
            // the files as they are: the Flatpak finds those in the folders it may read
            trace(QStringLiteral("no portal: the paths as they are"));
            start(owner, files, mailer, PaneroSendMailCommand::compose(mailer, subject, files));
            return;
        }
        start(owner, files, mailer, PaneroSendMailCommand::compose(mailer, subject, seen));
    });
    const QString appId = mailer.flatpak;
    watcher->setFuture(QtConcurrent::run([appId, files]() {
        return forFlatpak(appId, files);
    }));
}

/// No mail program here takes attachments: show the files marked, to attach them by hand.
void noMailer(QWidget *window, const QStringList &files, const QList<Mailer> &installed)
{
    trace(QStringLiteral("no mailer installed=%1").arg(installed.size()));
    if (!installed.isEmpty()) {
        // the desktop's mail program is a web mail or a browser; a mail program that
        // can attach is installed too
        PaneroPopup popup(window, PaneroPopup::Question, i18n("The desktop's mail program cannot attach files"),
                          i18n("%1 can. With a web mail, attach them yourself: Panero can show them in their folder, marked.",
                               installed.constFirst().name));
        popup.addButton(i18n("Close"), QIcon(), 3, PaneroPopup::Cancel);
        popup.addButton(i18n("&Show the Files"), QIcon(), 2, PaneroPopup::Secondary);
        popup.addButton(i18n("Send with %1", installed.constFirst().name), QIcon(), 1, PaneroPopup::Primary);
        const int answer = popup.run();
        if (answer == 1)
            launch(window, files, installed.constFirst());
        if (answer != 2)
            return;
    } else {
        PaneroPopup popup(window, PaneroPopup::Information, i18n("No mail program here can attach files"),
                          i18n("Panero gives files to a mail program such as Thunderbird or Evolution. With a web mail, attach them yourself: "
                               "Panero can show them in their folder, marked."));
        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
        popup.addButton(i18n("&Show the Files"), QIcon(), 1, PaneroPopup::Primary);
        if (popup.run() != 1)
            return;
    }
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
    QList<Mailer> installed;
    const Mailer mailer = desktopMailer(&installed);
    trace(QStringLiteral("files=%1 folders=%2 total=%3 photos=%4 mailer=%5")
              .arg(files.size())
              .arg(folders)
              .arg(total)
              .arg(photos)
              .arg(mailer.kind == Kind::None ? QString() : mailer.name));
    if (files.isEmpty()) {
        PaneroPopup popup(window, PaneroPopup::Information, i18n("Folders cannot be attached to an e-mail"),
                          i18n("Pack them into one file first (Compress…), then send that."));
        popup.addButton(i18n("Close"), QIcon(), 2, PaneroPopup::Cancel);
        popup.run();
        return;
    }
    if (mailer.kind == Kind::None) {
        noMailer(window, files, installed);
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
            sendSmaller(window, files, [owner, mailer](const QStringList &smaller) {
                launch(owner, smaller, mailer);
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
    launch(window, files, mailer);
}
}

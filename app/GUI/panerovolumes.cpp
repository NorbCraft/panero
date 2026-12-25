/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerovolumes.h"

#include "../Dialogs/paneromessage.h"
#include "../Dialogs/paneropopupparts.h"

#include <KI18n/KLocalizedString>
#include <Solid/Device>
#include <Solid/GenericInterface>
#include <Solid/OpticalDrive>
#include <Solid/StorageAccess>
#include <Solid/StorageVolume>

#include <QApplication>
#include <QPointer>
#include <QSet>
#ifndef Q_OS_WIN
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#endif

namespace
{
/// Drives with a request that is not answered yet: a second click changes nothing.
QSet<QString> &busy()
{
    static QSet<QString> udis;
    return udis;
}

QString nameOf(const Solid::Device &device)
{
    const auto *volume = device.as<Solid::StorageVolume>();
    return volume && !volume->label().isEmpty() ? volume->label() : device.description();
}

/// One request: its connections end with it. (Never a child of the parent widget: a closed
/// window would leave the drive marked as busy.)
QObject *newRequest(const QString &udi)
{
    busy() << udi;
    auto *request = new QObject(qApp);
    QObject::connect(request, &QObject::destroyed, qApp, [udi]() { busy().remove(udi); });
    return request;
}

QString reasonOf(Solid::ErrorType error, const QVariant &details)
{
    switch (error) {
    case Solid::UserCanceled:
        return QString();
    case Solid::UnauthorizedOperation:
        return i18n("You are not allowed to do this with this drive.");
    case Solid::DeviceBusy:
        return i18n("It is in use. Close the files and programs that use it, then try again.");
    default:
        return PaneroVolumes::explain(details.toString());
    }
}

struct Request {
    QString udi;
    QString name;
    QPointer<QWidget> parent;
    PaneroVolumes::Done done;
    PaneroVolumes::Failed failed;

    void fail(const QString &reason) const
    {
        if (failed)
            failed(reason);
        else if (!reason.isEmpty())
            PaneroMessage::error(parent, i18n("“%1” could not be mounted.\n%2", name, reason));
    }
    void succeed(const QString &folder) const
    {
        if (done)
            done(folder);
    }
};

#ifndef Q_OS_WIN
const char Service[] = "org.freedesktop.UDisks2";

/// Calls UDisks and gives its answer to @p answered (in the GUI thread). It may take a
/// while: opening a drive with a password takes seconds, and the system may ask as well.
void callUDisks(const QString &object, const char *interface, const char *method, const QVariantList &arguments, QObject *request,
                const std::function<void(const QDBusMessage &)> &answered)
{
    QDBusMessage call = QDBusMessage::createMethodCall(QLatin1String(Service), object, QLatin1String(interface), QLatin1String(method));
    call.setArguments(arguments);
    call.setInteractiveAuthorizationAllowed(true);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call, 5 * 60 * 1000), request);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, request, [answered](QDBusPendingCallWatcher *watcher) {
        const QDBusMessage reply = watcher->reply();
        watcher->deleteLater();
        answered(reply);
    });
}

bool stoppedByUser(const QDBusMessage &reply)
{
    return reply.errorName().endsWith(QLatin1String(".NotAuthorizedDismissed")) || reply.errorName().endsWith(QLatin1String(".Cancelled"));
}

void mountOpened(const QString &opened, const Request &r, QObject *request)
{
    callUDisks(opened, "org.freedesktop.UDisks2.Filesystem", "Mount", {QVariantMap()}, request, [r, request](const QDBusMessage &reply) {
        request->deleteLater();
        if (reply.type() == QDBusMessage::ReplyMessage)
            r.succeed(reply.arguments().value(0).toString());
        else if (stoppedByUser(reply))
            r.fail(QString());
        else if (reply.errorName() == QLatin1String("org.freedesktop.DBus.Error.UnknownMethod")
                 || reply.errorName() == QLatin1String("org.freedesktop.DBus.Error.UnknownInterface"))
            r.fail(i18n("The password is right, but there is no file system in it that can be shown."));
        else
            r.fail(PaneroVolumes::explain(reply.errorMessage()));
    });
}

void unlock(const Request &r, bool wrong)
{
    PaneroFieldPopup ask(r.parent ? r.parent->window() : QApplication::activeWindow(),
                         wrong ? i18n("Wrong password for “%1”", r.name) : i18n("“%1” is protected", r.name),
                         i18n("Enter its password to open the drive."), QIcon::fromTheme(QStringLiteral("object-locked")));
    ask.setObjectName(QStringLiteral("paneroDrivePassword"));
    ask.setPassword();
    ask.setVerb(i18n("Open"), QIcon::fromTheme(QStringLiteral("object-unlocked")));
    bool ok = false;
    const QString typed = ask.ask(&ok);
    if (!ok) {
        r.fail(QString());
        return;
    }
    QObject *request = newRequest(r.udi);
    callUDisks(r.udi, "org.freedesktop.UDisks2.Encrypted", "Unlock", {typed, QVariantMap()}, request, [r, request](const QDBusMessage &reply) {
        if (reply.type() == QDBusMessage::ReplyMessage) {
            mountOpened(reply.arguments().value(0).value<QDBusObjectPath>().path(), r, request);
            return;
        }
        delete request;
        const QString text = reply.errorMessage();
        // cryptsetup says for a wrong password "Operation not permitted" or "Incorrect passphrase"
        if (stoppedByUser(reply))
            r.fail(QString());
        else if (text.contains(QLatin1String("not permitted")) || text.contains(QLatin1String("passphrase"), Qt::CaseInsensitive))
            unlock(r, true);
        else
            r.fail(PaneroVolumes::explain(text));
    });
}
#endif
}

QString PaneroVolumes::explain(const QString &systemText)
{
    const auto says = [&systemText](const char *words) { return systemText.contains(QLatin1String(words), Qt::CaseInsensitive); };
    if (says("target is busy") || says("DeviceBusy"))
        return i18n("It is in use. Close the files and programs that use it, then try again.");
    if (says("unknown filesystem type"))
        return i18n("This computer cannot read its file system.");
    if (says("wrong fs type") || says("bad superblock") || says("structure needs cleaning"))
        return i18n("Its file system is damaged, or this computer cannot read it. “Format or Edit in Disks…” in the drive's menu can check it.");
    if (says("no medium"))
        return i18n("There is no disc or card in it.");
    if (says("not authorized"))
        return i18n("You are not allowed to do this with this drive.");
    return systemText.isEmpty() ? i18n("The system gave no reason.") : systemText;
}

void PaneroVolumes::mount(const QString &udi, QWidget *parent, const Done &done, const Failed &failed)
{
    if (busy().contains(udi)) {
        if (failed)
            failed(QString());
        return;
    }
    Solid::Device device(udi);
    auto *access = device.as<Solid::StorageAccess>();
    const Request r{udi, nameOf(device), parent, done, failed};
    if (!access) {
        r.fail(i18n("It is not connected any more."));
        return;
    }
    if (access->isAccessible()) {
        r.succeed(access->filePath());
        return;
    }
#ifndef Q_OS_WIN
    const auto *volume = device.as<Solid::StorageVolume>();
    if (volume && volume->usage() == Solid::StorageVolume::Encrypted && udi.startsWith(QLatin1String("/org/freedesktop/UDisks2/"))) {
        const auto *all = device.as<Solid::GenericInterface>();
        const QString opened = all ? all->property(QStringLiteral("CleartextDevice")).value<QDBusObjectPath>().path() : QString();
        if (opened.size() > 1) // the password was given before, only not mounted
            mountOpened(opened, r, newRequest(udi));
        else
            unlock(r, false);
        return;
    }
#endif
    QObject *request = newRequest(udi);
    QObject::connect(access, &Solid::StorageAccess::setupDone, request,
                     [r, request, access](Solid::ErrorType error, const QVariant &details, const QString &doneUdi) {
                         if (doneUdi != r.udi)
                             return;
                         QObject::disconnect(access, nullptr, request, nullptr);
                         request->deleteLater();
                         const auto *mounted = Solid::Device(r.udi).as<Solid::StorageAccess>();
                         if (error == Solid::NoError && mounted && mounted->isAccessible())
                             r.succeed(mounted->filePath());
                         else
                             r.fail(reasonOf(error, details));
                     });
    QObject::connect(access, &QObject::destroyed, request, &QObject::deleteLater);
    if (!access->setup()) { // nothing was started, no answer will come
        delete request;
        r.fail(explain(QString()));
    }
}

namespace
{
/// @p then: after it is unmounted
void unmountThen(const QString &udi, QWidget *parent, const std::function<void()> &then)
{
    if (busy().contains(udi))
        return;
    Solid::Device device(udi);
    auto *access = device.as<Solid::StorageAccess>();
    if (!access || !access->isAccessible()) {
        if (then)
            then();
        return;
    }
    const QString name = nameOf(device);
    const QPointer<QWidget> over(parent);
    const auto fail = [name, over](const QString &reason) {
        if (!reason.isEmpty())
            PaneroMessage::error(over, i18n("“%1” could not be unmounted.\n%2", name, reason));
    };
    QObject *request = newRequest(udi);
    QObject::connect(access, &Solid::StorageAccess::teardownDone, request,
                     [udi, request, access, fail, then](Solid::ErrorType error, const QVariant &details, const QString &doneUdi) {
                         if (doneUdi != udi)
                             return;
                         QObject::disconnect(access, nullptr, request, nullptr);
                         request->deleteLater();
                         if (error != Solid::NoError)
                             fail(reasonOf(error, details));
                         else if (then)
                             then();
                     });
    QObject::connect(access, &QObject::destroyed, request, &QObject::deleteLater);
    if (!access->teardown()) {
        delete request;
        fail(PaneroVolumes::explain(QString()));
    }
}
}

void PaneroVolumes::unmount(const QString &udi, QWidget *parent)
{
    unmountThen(udi, parent, std::function<void()>());
}

void PaneroVolumes::eject(const QString &udi, QWidget *parent)
{
    const QPointer<QWidget> over(parent);
    unmountThen(udi, parent, [udi, over]() {
        Solid::OpticalDrive *drive = nullptr;
        Solid::Device disc(udi);
        const QString name = nameOf(disc);
        for (Solid::Device d = disc; d.isValid() && !drive; d = d.parent())
            drive = d.as<Solid::OpticalDrive>();
        if (!drive)
            return;
        QObject *request = newRequest(udi);
        const auto finished = [over, name](Solid::ErrorType error, const QVariant &details) {
            const QString reason = error == Solid::NoError ? QString() : reasonOf(error, details);
            if (!reason.isEmpty())
                PaneroMessage::error(over, i18n("“%1” could not be ejected.\n%2", name, reason));
        };
        QObject::connect(drive, &Solid::OpticalDrive::ejectDone, request,
                         [request, drive, finished](Solid::ErrorType error, const QVariant &details, const QString &) {
                             QObject::disconnect(drive, nullptr, request, nullptr);
                             request->deleteLater();
                             finished(error, details);
                         });
        QObject::connect(drive, &QObject::destroyed, request, &QObject::deleteLater);
        if (!drive->eject()) {
            delete request;
            finished(Solid::OperationFailed, QVariant());
        }
    });
}

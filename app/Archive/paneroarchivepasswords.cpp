/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroarchivepasswords.h"

#include "../Dialogs/paneropopupparts.h"
#include "../krglobal.h"
#include "../../plugins/krarc/paneroarchivebus.h"

#include <QApplication>
#include <QCheckBox>
#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QDebug>
#include <QFileInfo>
#include <QLineEdit>
#include <QTimer>

#include <KI18n/KLocalizedString>

PaneroArchivePasswords::PaneroArchivePasswords(QObject *parent)
    : QObject(parent)
    , m_workers(new QDBusServiceWatcher(this))
{
    m_workers->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_workers, &QDBusServiceWatcher::serviceUnregistered, this, &PaneroArchivePasswords::workerLeft);
}

PaneroArchivePasswords *PaneroArchivePasswords::self()
{
    static auto *instance = new PaneroArchivePasswords(qApp);
    return instance;
}

void PaneroArchivePasswords::listen(QDBusConnection &bus)
{
    PaneroArchivePasswords *passwords = self();
    if (!bus.isConnected() || !bus.registerObject(QLatin1String(PaneroArchiveBus::ObjectPath), passwords, QDBusConnection::ExportScriptableSlots)) {
        qWarning() << "Archives cannot ask for passwords:" << bus.lastError();
        return;
    }
    passwords->m_workers->setConnection(bus);
    qputenv(PaneroArchiveBus::NameVariable, bus.baseService().toLatin1());
}

const PaneroArchivePasswords::Known *PaneroArchivePasswords::known(const QString &archive)
{
    const auto it = m_known.find(archive);
    if (it == m_known.end())
        return nullptr;
    if (it->until.hasExpired()) {
        m_known.erase(it);
        return nullptr;
    }
    if (!it->remember)
        it->until.setRemainingTime(KeepMs);
    return &*it;
}

QString PaneroArchivePasswords::ask(const QString &archive, bool wrong)
{
    return askNow(archive, wrong, false);
}

QString PaneroArchivePasswords::askNow(const QString &archive, bool wrong, bool forWorker)
{
    const QString name = QFileInfo(archive).fileName();
    const Known *before = wrong ? nullptr : known(archive);
    QWidget *parent = QApplication::activeWindow();
    PaneroFieldPopup popup(parent ? parent : krMainWindow, wrong ? i18n("That is not the password of “%1”", name) : i18n("“%1” is protected", name),
                           wrong ? i18n("Enter it again.") : i18n("Enter its password."), QIcon::fromTheme(QStringLiteral("object-locked")));
    popup.setObjectName(QStringLiteral("paneroArchivePassword"));
    popup.setPassword();
    QCheckBox *keep = popup.addCheckBox(i18n("Remember until Panero closes"));
    if (before) {
        popup.field()->setText(before->password);
        keep->setChecked(before->remember);
    } else if (wrong) {
        keep->setChecked(m_known.value(archive).remember);
    }
    popup.setVerb(i18n("Continue"), QIcon::fromTheme(QStringLiteral("object-unlocked")));

    if (forWorker)
        m_popup = &popup;
    const QString asking = m_asking; // Extract may ask while a worker does
    m_asking = archive;
    bool ok = false;
    const QString typed = popup.ask(&ok);
    m_asking = asking;

    QList<Request> same; // whoever waits for the same archive has its answer too
    for (int i = m_requests.size() - 1; i >= 0; --i) {
        if (m_requests.at(i).archive == archive)
            same.prepend(m_requests.takeAt(i));
    }
    if (ok) {
        Known now;
        now.password = typed;
        now.remember = keep->isChecked();
        now.until = now.remember ? QDeadlineTimer(QDeadlineTimer::Forever) : QDeadlineTimer(KeepMs);
        m_known.insert(archive, now);
        m_cancelled.remove(archive);
        QTimer::singleShot(KeepMs + 1000, this, [this]() {
            for (const QString &path : m_known.keys())
                if (m_known.value(path).until.hasExpired())
                    m_known.remove(path);
        });
    } else {
        m_cancelled.insert(archive, QDeadlineTimer(CancelledMs));
    }
    for (const Request &request : qAsConst(same))
        answer(request, ok ? PaneroArchiveBus::Given : PaneroArchiveBus::Cancelled, typed);
    if (!m_requests.isEmpty())
        QTimer::singleShot(0, this, &PaneroArchivePasswords::next);
    return ok ? typed : QString();
}

void PaneroArchivePasswords::password(const QString &archive, const QString &tried, bool mayAsk, const QDBusMessage &message)
{
    message.setDelayedReply(true);
    Request request;
    request.archive = archive;
    request.tried = tried;
    request.message = message;
    const Known *password = known(archive);
    if (password && password->password != tried) { // also when another job has asked meanwhile
        answer(request, PaneroArchiveBus::Given, password->password);
        return;
    }
    if (!mayAsk) {
        answer(request, PaneroArchiveBus::NotAsked);
        return;
    }
    if (!m_cancelled.value(archive, QDeadlineTimer(0)).hasExpired()) {
        answer(request, PaneroArchiveBus::Cancelled);
        return;
    }
    m_requests.append(request);
    m_workers->addWatchedService(message.service());
    QTimer::singleShot(0, this, &PaneroArchivePasswords::next);
}

void PaneroArchivePasswords::forget(const QString &archive, const QString &tried)
{
    if (m_known.value(archive).password == tried)
        m_known.remove(archive);
}

void PaneroArchivePasswords::next()
{
    if (m_requests.isEmpty() || !m_asking.isEmpty())
        return; // ask() answers those of its archive; the others follow below
    if (PaneroPopup::isAsking()) { // another question comes first
        if (!m_waiting) {
            m_waiting = true;
            QTimer::singleShot(200, this, [this]() {
                m_waiting = false;
                next();
            });
        }
        return;
    }
    const Request request = m_requests.constFirst();
    askNow(request.archive, !request.tried.isEmpty(), true); // answers it
}

void PaneroArchivePasswords::workerLeft(const QString &service)
{
    m_workers->removeWatchedService(service);
    bool wanted = false;
    for (int i = m_requests.size() - 1; i >= 0; --i) {
        if (m_requests.at(i).message.service() == service)
            m_requests.removeAt(i);
        else
            wanted = wanted || m_requests.at(i).archive == m_asking;
    }
    // the job was cancelled: nobody waits for the answer
    if (m_popup && !m_asking.isEmpty() && !wanted)
        m_popup->reject();
}

void PaneroArchivePasswords::answer(const Request &request, int what, const QString &password)
{
    QDBusConnection::sessionBus().send(request.message.createReply(QVariantList{what, password}));
}

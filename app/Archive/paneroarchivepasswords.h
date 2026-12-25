/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROARCHIVEPASSWORDS_H
#define PANEROARCHIVEPASSWORDS_H

#include <QDBusMessage>
#include <QDeadlineTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class PaneroPopup;
class QDBusConnection;
class QDBusServiceWatcher;

/**
 * The passwords of archives (D-059 P1, D-072), asked with one pop-up in all of Panero: for
 * Extract and Test, which run here, and for the archive worker (kio_krarc), which reads the
 * files of an archive that is open in a panel and asks over the bus, on Windows over a
 * private pipe (plugins/krarc/paneroarchivebus.h).
 *
 * A password is kept in memory only: until Panero closes when the user says so, otherwise
 * for a few minutes, so that the next file of the archive does not ask again. Nothing goes
 * to a wallet or a file.
 */
class PaneroArchivePasswords : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", PANERO_APP_ID ".Archives")
public:
    static PaneroArchivePasswords *self();

    /// Lets the archive workers that are started from now on ask this process.
#ifdef Q_OS_WIN
    static void listen();
#else
    static void listen(QDBusConnection &bus);
#endif

    /// Asks for the password of @p archive (a path); a null string when it was cancelled.
    /// A password that is known is filled in, so that Enter takes it. @p wrong: the one
    /// given before was not right.
    QString ask(const QString &archive, bool wrong = false);

    static constexpr int KeepMs = 5 * 60 * 1000;
    /// After Cancel: what else asks for the same archive at that moment is cancelled too.
    static constexpr int CancelledMs = 1000;

public Q_SLOTS:
    /// For the archive worker: answers (PaneroArchiveBus::Answer, password). @p tried: the
    /// password that was not right, empty at the first time.
    Q_SCRIPTABLE void password(const QString &archive, const QString &tried, bool mayAsk, const QDBusMessage &message);
    /// @p tried was not the password of @p archive, and the job could not ask again.
    Q_SCRIPTABLE Q_NOREPLY void forget(const QString &archive, const QString &tried);

private:
    struct Known {
        QString password;
        bool remember = false;
        QDeadlineTimer until;
    };
    struct Request {
        QString archive;
        QString tried;
        QString worker; ///< its name on the bus, or its process id
        std::function<void(const QVariantList &)> reply;
    };

    explicit PaneroArchivePasswords(QObject *parent);
    /// The password known for @p archive, or nullptr.
    const Known *known(const QString &archive);
    QString askNow(const QString &archive, bool wrong, bool forWorker);
    void asked(const Request &request, bool mayAsk);
    void next();
    void watch(const QString &worker);
    void workerLeft(const QString &worker);
    static void answer(const Request &request, int what, const QString &password = QString());

    QHash<QString, Known> m_known;
    QHash<QString, QDeadlineTimer> m_cancelled;
    QList<Request> m_requests;
    QString m_asking; ///< the archive of the open pop-up
    QPointer<PaneroPopup> m_popup; ///< of a worker's request
#ifndef Q_OS_WIN
    QDBusServiceWatcher *m_workers;
#endif
    bool m_waiting = false;
};

#endif // PANEROARCHIVEPASSWORDS_H

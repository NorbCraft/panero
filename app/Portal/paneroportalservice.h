/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPORTALSERVICE_H
#define PANEROPORTALSERVICE_H

#include "paneroportalrequest.h"

#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QObject>
#include <QPointer>
#include <QStringList>

class QProcess;
class QTimer;

/**
 * org.freedesktop.impl.portal.FileChooser in `panero-portal` (FM-8): each
 * request starts Panero's chooser (`panero --portal-chooser`) as a child
 * process and answers with what it chose. The program's dialog never fails
 * because of Panero: when the chooser cannot start, shows no window within
 * 5 seconds, or ends without an answer (a crash, a kill), the same request
 * goes to the next backend of the configuration (GNOME's, then GTK's) and
 * its answer is passed on.
 */
class PaneroPortalFileChooser : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.FileChooser")
public:
    explicit PaneroPortalFileChooser(QObject *parent = nullptr);

    /// Requests still open (none: the process may end).
    int openRequests() const;

public Q_SLOTS:
    uint OpenFile(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window, const QString &title, const QVariantMap &options,
                  QVariantMap &results);
    uint SaveFile(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window, const QString &title, const QVariantMap &options,
                  QVariantMap &results);
    uint SaveFiles(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window, const QString &title, const QVariantMap &options,
                   QVariantMap &results);

Q_SIGNALS:
    void requestsChanged();

private:
    void start(PaneroPortal::Method method);
    int m_open = 0;
};

/// org.freedesktop.impl.portal.Request at a request's handle: the program may close it.
class PaneroPortalRequestObject : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
public:
    explicit PaneroPortalRequestObject(QObject *parent)
        : QObject(parent)
    {
    }

public Q_SLOTS:
    void Close()
    {
        Q_EMIT closeRequested();
    }

Q_SIGNALS:
    void closeRequested();
};

/// One request: Panero's chooser, else the fallback backends one after another.
class PaneroPortalJob : public QObject
{
    Q_OBJECT
public:
    PaneroPortalJob(PaneroPortal::Method method, const QDBusMessage &message, QObject *parent);
    ~PaneroPortalJob() override;
    void start();

    /// Seconds the chooser has to show its window before the fallback takes over.
    static int showTimeout();

Q_SIGNALS:
    void finished();

private:
    void readChooser();
    void chooserEnded();
    void fallback(const QString &reason);
    void tryNextFallback();
    void reply(uint response, const QVariantMap &results);
    void close();
    QString chooserProgram() const;

    PaneroPortal::Method m_method;
    QDBusMessage m_message;
    QDBusObjectPath m_handle;
    QVariantMap m_options;
    PaneroPortalRequestObject *m_request = nullptr;
    QProcess *m_chooser = nullptr;
    QTimer *m_showTimer = nullptr;
    QByteArray m_output;
    bool m_shown = false;
    bool m_replied = false;
    bool m_closed = false;
    QStringList m_fallbacks;
    QString m_fallback; ///< the backend handling the request now, if any
    int m_id = 0;
};

#endif // PANEROPORTALSERVICE_H

/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGEVIEWERSERVICE_H
#define PANEROIMAGEVIEWERSERVICE_H

#include <QObject>
#include <QSet>
#include <QStringList>

class PaneroImageViewerService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", PANERO_APP_ID ".ImageViewer")

public:
    using QObject::QObject;

    /// No viewer window is open or opening.
    bool isIdle() const
    {
        return m_windows == 0 && m_pending == 0;
    }

public Q_SLOTS:
    Q_SCRIPTABLE bool openImages(const QStringList &files);
    /// As openImages(); @p activationToken (the launch's X11 startup id or
    /// Wayland activation token) lets the new window come to the front.
    Q_SCRIPTABLE bool openImagesActivated(const QStringList &files, const QString &activationToken);
    /// Answers at once: a new Panero asks it first, so it does not wait for a busy one (main.cpp).
    Q_SCRIPTABLE bool isRunning() const
    {
        return true;
    }

Q_SIGNALS:
    void showInManager(const QString &path, const QSet<QString> &marks);
    void idle();

private:
    void showWindow(const QStringList &paths, const QString &first, const QString &activationToken);
    void checkIdle();
    int m_windows = 0;
    int m_pending = 0;
};

#endif // PANEROIMAGEVIEWERSERVICE_H

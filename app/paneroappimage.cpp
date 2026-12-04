/*
    SPDX-FileCopyrightText: 2026 Panero contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroappimage.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDebug>
#include <QFileInfo>
#include <QProcess>

#include <csignal>
#include <sys/prctl.h>

namespace
{
/// a helper that ends with Panero, also when Panero is killed
class HelperProcess : public QProcess
{
public:
    using QProcess::QProcess;

protected:
    void setupChildProcess() override
    {
        ::prctl(PR_SET_PDEATHSIG, SIGTERM);
    }
};

bool traced()
{
    return qEnvironmentVariableIsSet("PANERO_UI_TRACE");
}
}

bool PaneroAppImage::isAppImage()
{
    return !qEnvironmentVariableIsEmpty("APPIMAGE");
}

void PaneroAppImage::startHelpers(QDBusConnection &bus)
{
    if (!isAppImage() || !bus.isConnected() || !bus.interface())
        return;
    const QString name = QStringLiteral("org.kde.kiod5");
    QDBusConnectionInterface *iface = bus.interface();
    if (iface->isServiceRegistered(name).value()) {
        if (traced())
            fprintf(stderr, "ui: appimage kiod5=system-running\n");
        return;
    }
    const QStringList activatable = iface->activatableServiceNames().value();
    if (activatable.contains(name)) {
        if (traced())
            fprintf(stderr, "ui: appimage kiod5=system\n");
        return;
    }
    // next to the program, where usr/bin/qt.conf points it to the bundled plugins
    const QString kiod = QCoreApplication::applicationDirPath() + QStringLiteral("/kiod5");
    if (!QFileInfo(kiod).isExecutable()) {
        qWarning() << "AppImage: no kiod5 inside, password prompts of KIO are not available";
        return;
    }
    auto *process = new HelperProcess(QCoreApplication::instance());
    process->setProgram(kiod);
    process->setProcessChannelMode(QProcess::ForwardedChannels);
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, process, [process]() {
        process->terminate();
        if (!process->waitForFinished(2000))
            process->kill();
    });
    process->start();
    if (traced())
        fprintf(stderr, "ui: appimage kiod5=bundled\n");
}

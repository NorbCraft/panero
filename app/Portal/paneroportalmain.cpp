/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// panero-portal (FM-8, D-057 FM8): the desktop portal's backend for other
// programs' Open and Save dialogs. D-Bus starts it when the portal first needs
// it (org.freedesktop.impl.portal.desktop.panero); it shows Panero's chooser,
// or hands the request to the desktop's own dialog.

#include "paneroportalconfig.h"
#include "paneroportalrequest.h"
#include "paneroportalservice.h"

#include <QCoreApplication>
#include <QDBusConnection>

#include <cstdio>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("panero-portal"));
    PaneroPortal::registerTypes();

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        std::fprintf(stderr, "panero-portal: no session bus\n");
        return 1;
    }
    PaneroPortalFileChooser chooser;
    if (!bus.registerObject(QStringLiteral("/org/freedesktop/portal/desktop"), &chooser, QDBusConnection::ExportAllSlots)) {
        std::fprintf(stderr, "panero-portal: cannot register the object: %s\n", qPrintable(bus.lastError().message()));
        return 1;
    }
    if (!bus.registerService(QLatin1String(PaneroPortalConfig::ServiceName))) {
        std::fprintf(stderr, "panero-portal: %s is taken: %s\n", PaneroPortalConfig::ServiceName, qPrintable(bus.lastError().message()));
        return 1;
    }
    // The session is over: nobody can ask any more (QtDBus itself only stops listening).
    bus.connect(QString(), QStringLiteral("/org/freedesktop/DBus/Local"), QStringLiteral("org.freedesktop.DBus.Local"), QStringLiteral("Disconnected"), &app,
                SLOT(quit()));
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        qInfo("ui: portal ready fallback=%s", qPrintable(PaneroPortalConfig::fallbackBackends().join(QLatin1Char(','))));
    return app.exec();
}

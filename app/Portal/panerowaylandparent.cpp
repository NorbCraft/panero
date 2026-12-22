/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerowaylandparent.h"

#include <KWayland/Client/connection_thread.h>
#include <KWayland/Client/registry.h>
#include <KWayland/Client/surface.h>
#include <KWayland/Client/xdgforeign.h>

#include <QPointer>
#include <QWindow>

using namespace KWayland::Client;

namespace PaneroWaylandParent
{
void set(QWindow *window, const QString &handle)
{
    // all of it belongs to the window: gone with it
    ConnectionThread *connection = ConnectionThread::fromApplication(window);
    if (!connection)
        return;
    auto *registry = new Registry(window);
    registry->create(connection);
    QObject::connect(registry, &Registry::interfacesAnnounced, window, [window, registry, handle]() {
        const Registry::AnnouncedInterface found = registry->interface(Registry::Interface::XdgImporterUnstableV2);
        Surface *surface = found.name != 0 ? Surface::fromWindow(window) : nullptr;
        if (!surface)
            return;
        XdgImporter *importer = registry->createXdgImporter(found.name, found.version, window);
        XdgImported *parent = importer->importTopLevel(handle, window);
        parent->setParentOf(surface);
        if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
            qInfo("ui: portal chooser above the program's window (Wayland)");
    });
    registry->setup();
}
}

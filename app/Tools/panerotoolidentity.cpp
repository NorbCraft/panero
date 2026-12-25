/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotoolidentity.h"
#include "panerowindowfront.h"

#include <QGuiApplication>
#include <QWidget>

#ifdef PANERO_HAVE_TOOL_XCB
#include <cstdlib>
#include <xcb/xcb.h>
#endif

namespace PaneroToolIdentity
{
QString desktopId(const QString &tool)
{
    return QStringLiteral(PANERO_APP_ID ".") + tool;
}

void show(QWidget *window, const QString &tool)
{
    const QString id = desktopId(tool);
    // Qt 5 takes the Wayland app ID when it builds each native window.
    const QString previous = QGuiApplication::desktopFileName();
    QGuiApplication::setDesktopFileName(id);
    window->winId();
#ifdef PANERO_HAVE_TOOL_XCB
    if (QGuiApplication::platformName() == QLatin1String("xcb")) {
        // X11: WM_CLASS is set once by Qt from the program's name; replace it
        QGuiApplication::sync();
        xcb_connection_t *connection = xcb_connect(nullptr, nullptr);
        if (!xcb_connection_has_error(connection)) {
            QByteArray windowClass = id.toLatin1();
            windowClass.append(char(0));
            windowClass.append(id.toLatin1());
            windowClass.append(char(0));
            const auto request = xcb_change_property_checked(connection, XCB_PROP_MODE_REPLACE, static_cast<xcb_window_t>(window->winId()),
                                                             XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, static_cast<uint32_t>(windowClass.size()),
                                                             windowClass.constData());
            if (xcb_generic_error_t *error = xcb_request_check(connection, request)) {
                qWarning("Could not set the window class of %s (XCB error %u).", qPrintable(id), unsigned(error->error_code));
                std::free(error);
            }
        }
        xcb_disconnect(connection);
    }
#endif
    window->show();
    QGuiApplication::setDesktopFileName(previous);
    if (!PaneroWindowFront::launchToken().isEmpty())
        PaneroWindowFront::bring(window); // another program asked for it: in front of that one
}
} // namespace PaneroToolIdentity

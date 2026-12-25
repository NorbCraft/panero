/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerotoolidentity.h"
#include "panerowindowfront.h"

#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QMargins>
#include <QScreen>
#include <QWidget>
#include <QWindow>

#ifdef PANERO_HAVE_TOOL_XCB
#include <cstdlib>
#include <xcb/xcb.h>
#endif

#ifdef Q_OS_WIN
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <initguid.h> // (the names of the properties are made in this file)
#include <propkey.h>

#include <string>

namespace
{
/// The taskbar groups @p window with the others of its tool and pins the tool's own program.
void setTaskbarIdentity(HWND window, const QString &tool)
{
    const QString name = tool == QLatin1String("imageviewer") ? QStringLiteral("Photos")
        : tool == QLatin1String("pdf")                        ? QStringLiteral("PDF")
                                                              : tool.left(1).toUpper() + tool.mid(1);
    const QString program = QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + QStringLiteral("/panero-%1.exe").arg(name.toLower()));
    IPropertyStore *store = nullptr;
    if (FAILED(SHGetPropertyStoreForWindow(window, IID_IPropertyStore, reinterpret_cast<void **>(&store))))
        return;
    const auto set = [store](const PROPERTYKEY &key, const QString &text) {
        std::wstring copy = text.toStdWString();
        PROPVARIANT value{};
        value.vt = VT_LPWSTR;
        value.pwszVal = &copy[0]; // (the store takes a copy)
        store->SetValue(key, value);
    };
    // what a pin starts comes before the ID (Microsoft: "must be set before")
    set(PKEY_AppUserModel_RelaunchCommand, QLatin1Char('"') + program + QLatin1Char('"'));
    set(PKEY_AppUserModel_RelaunchDisplayNameResource, QStringLiteral("Panero ") + name);
    set(PKEY_AppUserModel_RelaunchIconResource, program + QStringLiteral(",0"));
    set(PKEY_AppUserModel_ID, QStringLiteral("NorbCraft.Panero.") + name);
    store->Commit();
    store->Release();
}

/// Windows lets a new window reach under the taskbar and over the edge of a small screen
/// (1024 x 768: the Player's buttons were not in sight). Its native window exists already.
void fitOntoScreen(QWidget *window)
{
    const QWindow *native = window->windowHandle();
    if (!native || !native->screen() || window->isVisible() || (window->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)))
        return;
    const QRect screen = native->screen()->availableGeometry();
    const QMargins frame = native->frameMargins();
    const QRect inside = screen.marginsRemoved(frame); // where the content of a window may be
    const QSize size = window->size().boundedTo(inside.size()).expandedTo(window->minimumSize());
    if (size != window->size())
        window->resize(size);
    const QPoint now = native->geometry().topLeft();
    const QPoint place(qBound(inside.left(), now.x(), qMax(inside.left(), inside.right() + 1 - size.width())),
                       qBound(inside.top(), now.y(), qMax(inside.top(), inside.bottom() + 1 - size.height())));
    if (place != now)
        window->move(place - QPoint(frame.left(), frame.top())); // (a window's place is that of its frame)
}
}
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
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == QLatin1String("windows"))
        setTaskbarIdentity(reinterpret_cast<HWND>(window->winId()), tool);
    if (window->windowIcon().isNull() || window->windowIcon().cacheKey() == QGuiApplication::windowIcon().cacheKey())
        window->setWindowIcon(QIcon::fromTheme(id));
    fitOntoScreen(window);
#endif
    window->show();
    QGuiApplication::setDesktopFileName(previous);
    if (!PaneroWindowFront::launchToken().isEmpty())
        PaneroWindowFront::bring(window); // another program asked for it: in front of that one
}
} // namespace PaneroToolIdentity

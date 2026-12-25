# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Other programs' Open and Save dialogs (FM-8, D-057 FM8): Panero's chooser through the
# desktop portal, as an opt-in switch (Settings › Desktop Integration). Linux only.

# The requests and answers of org.freedesktop.impl.portal.FileChooser and the rules of
# portals.conf; no widgets (the backend, the Settings switch and the tests)
add_library(PaneroPortalCore STATIC paneroportalrequest.cpp paneroportalconfig.cpp)
set_target_properties(PaneroPortalCore PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(PaneroPortalCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PaneroPortalCore PUBLIC Qt5::Core Qt5::DBus)

# The chooser's window inside the panero program (panero --portal-chooser)
add_library(PaneroPortalChooser STATIC paneroportalchooser.cpp)
target_link_libraries(PaneroPortalChooser PUBLIC Qt5::Widgets PRIVATE ToolKit PaneroPopups KF5::ConfigCore KF5::I18n)
if(KF5Wayland_FOUND)
    target_sources(PaneroPortalChooser PRIVATE panerowaylandparent.cpp)
    target_compile_definitions(PaneroPortalChooser PRIVATE PANERO_HAVE_KWAYLAND)
    target_link_libraries(PaneroPortalChooser PRIVATE KF5::WaylandClient)
endif()

# The backend: a small process on the session bus, started by D-Bus when the portal needs it.
# It finds the panero program from its own place (…/libexec/panero → …/bin), also in a test stage.
file(RELATIVE_PATH _panero_bin_relative "${KDE_INSTALL_FULL_LIBEXECDIR}/panero" "${KDE_INSTALL_FULL_BINDIR}")
add_executable(panero-portal paneroportalmain.cpp paneroportalservice.cpp)
target_link_libraries(panero-portal PaneroPortalCore Qt5::DBus)
target_compile_definitions(panero-portal PRIVATE PANERO_PORTAL_BIN_RELATIVE="${_panero_bin_relative}")
install(TARGETS panero-portal DESTINATION ${KDE_INSTALL_LIBEXECDIR}/panero)

set(PANERO_PORTAL_EXEC "${KDE_INSTALL_FULL_LIBEXECDIR}/panero/panero-portal")
configure_file(org.freedesktop.impl.portal.desktop.panero.service.in
               ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.panero.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.panero.service DESTINATION ${KDE_INSTALL_DBUSSERVICEDIR})
# No UseIn: the portal uses it only when portals.conf names it (the switch)
install(FILES panero.portal DESTINATION ${KDE_INSTALL_DATADIR}/xdg-desktop-portal/portals)

panero_port_ready(PaneroPortalCore)
panero_port_ready(PaneroPortalChooser)
panero_port_ready(panero-portal)

# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# App-wide help (D-024): keyboard shortcut overview (F1), What's New, Report a
# Problem, settings export/import. panerowhatsnewnotes.cpp and
# panerosettingsarchive.cpp have no windows and are unit-tested.

add_library(PaneroHelp STATIC
    panerohelp.cpp
    paneroshortcutsdialog.cpp
    panerowhatsnew.cpp
    panerowhatsnewnotes.cpp
    paneroreportproblem.cpp
    panerosettingstransfer.cpp
    panerosettingsarchive.cpp
)
# krusaderversion.h (version, homepage) is generated in the app folder
target_include_directories(PaneroHelp PRIVATE ${CMAKE_BINARY_DIR}/app)
target_link_libraries(PaneroHelp
    Qt5::Widgets
    KF5::Archive
    KF5::ConfigCore
    KF5::ConfigWidgets
    KF5::CoreAddons
    KF5::I18n
    KF5::Notifications
    KF5::Parts
    KF5::WidgetsAddons
    KF5::XmlGui
    ToolKitData
)

# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(PaneroHelp)

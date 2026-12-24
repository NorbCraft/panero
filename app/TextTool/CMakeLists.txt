# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# Panero Text (Phase 31, TOOLS-SPEC §8.1): a tool plugin on the tool kit, with Kate's
# editor component (KTextEditor). Built when KTextEditor's development files are found;
# loaded on the first text file opened in it.

add_library(panero_text MODULE
    panerotexttool.cpp
    panerotextdocument.cpp
    panerobytesview.cpp
    panerotextremote.cpp
    panerotextwriter.cpp
)
target_link_libraries(panero_text
    ToolKit
    PaneroToolIdentity
    PaneroPopups
    PaneroSlowPaths
    KF5::Archive
    KF5::TextEditor
    KF5::ConfigCore
    KF5::CoreAddons
    KF5::I18n
    KF5::KIOCore
    KF5::WidgetsAddons
    KF5::XmlGui
    Qt5::Widgets
    Qt5::Concurrent
)
set_target_properties(panero_text PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/tools)
install(TARGETS panero_text DESTINATION ${PANERO_PRIVATE_PLUGIN_DIR}/tools)

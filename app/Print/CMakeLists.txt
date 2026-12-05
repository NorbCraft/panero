# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# Print Photos (Phase 23, dev/PRINT-PLAN.md): sizes, layout and output
# without widgets (unit-tested), and the window.

add_library(PrintData STATIC paneroprintlayout.cpp paneroprintrender.cpp)
target_link_libraries(PrintData
    PUBLIC Qt5::Gui Qt5::PrintSupport
    PRIVATE ImageViewerData KF5::I18n
)

add_library(Print STATIC paneroprintwindow.cpp paneroprintsheetview.cpp)
target_link_libraries(Print
    PUBLIC Qt5::Widgets PrintData
    PRIVATE ImageViewerData PaneroSlowPaths Qt5::Concurrent KF5::ConfigCore KF5::I18n KF5::WidgetsAddons
)

if(BUILD_TESTING)
    include(ECMAddTests)
    find_package(Qt5Test REQUIRED)
    ecm_add_test(../../autotests/paneroprinttest.cpp
        LINK_LIBRARIES Qt5::Test PrintData KF5::I18n)
endif()

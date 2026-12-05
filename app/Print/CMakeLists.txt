# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# Print Photos (Phase 23, dev/PRINT-PLAN.md): sizes, layout and output
# without widgets (unit-tested), and the Crop and Sheet views of the image
# viewer's Print mode (D-052; the mode itself is in ImageViewer).

add_library(PrintData STATIC paneroprintlayout.cpp paneroprintrender.cpp)
target_link_libraries(PrintData
    PUBLIC Qt5::Gui Qt5::PrintSupport
    PRIVATE ImageViewerData KF5::I18n
)

add_library(Print STATIC paneroprintcropview.cpp paneroprintsheetview.cpp)
target_link_libraries(Print
    PUBLIC Qt5::Widgets PrintData
    PRIVATE KF5::I18n
)

if(BUILD_TESTING)
    include(ECMAddTests)
    find_package(Qt5Test REQUIRED)
    ecm_add_test(../../autotests/paneroprinttest.cpp
        LINK_LIBRARIES Qt5::Test PrintData KF5::I18n)
endif()

# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# Print Photos (Phase 23, dev/PRINT-PLAN.md): sizes, layout and output
# without widgets (unit-tested), and the sheet view of the image viewer's
# Print and Photo Sheet modes (D-053; the modes are in ImageViewer, the
# crop is Edit's canvas).

add_library(PrintData STATIC paneroprintlayout.cpp paneroprintrender.cpp paneroprintjob.cpp)
target_link_libraries(PrintData
    PUBLIC Qt5::Gui Qt5::PrintSupport ImageViewerData
    PRIVATE KF5::I18n
)

if(WIN32)
    # Windows has no CUPS: the pages are drawn for its printers (D-077 W8)
    add_library(PaneroWinPrinter STATIC panerowinprinter.cpp)
    set_target_properties(PaneroWinPrinter PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(PaneroWinPrinter PUBLIC Qt5::Widgets PRIVATE KF5::I18n winspool gdi32)
    target_link_libraries(PrintData PUBLIC PaneroWinPrinter)
    panero_port_ready(PaneroWinPrinter)
endif()

add_library(Print STATIC paneroprintsheetview.cpp)
target_link_libraries(Print
    PUBLIC Qt5::Widgets PrintData
    PRIVATE KF5::I18n
)

if(BUILD_TESTING)
    include(ECMAddTests)
    find_package(Qt5Test REQUIRED)
    ecm_add_test(../../autotests/paneroprinttest.cpp
        LINK_LIBRARIES Qt5::Test PrintData KF5::I18n)
    target_compile_definitions(paneroprinttest PRIVATE PANERO_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
endif()

# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(PrintData)
panero_port_ready(Print)

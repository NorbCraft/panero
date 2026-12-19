# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Import photos and videos from a phone, a camera or a card (PH-2, TOOLS-SPEC §4.1, D-057 PH1).

# The rules and the record of what was imported: no widgets, unit-tested
add_library(PhotoImportData STATIC paneroimportrules.cpp)
set_target_properties(PhotoImportData PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(PhotoImportData PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PhotoImportData PUBLIC Qt5::Core)

# The device notice in a file panel, the Import view and the copying
add_library(PhotoImport STATIC paneroimportscan.cpp paneroimportrun.cpp paneroimportview.cpp paneroimportpanel.cpp)
target_link_libraries(PhotoImport
    PUBLIC Qt5::Widgets PhotoImportData
    PRIVATE ToolKit ImageViewerData JobMan PaneroPopups Qt5::Concurrent KF5::ConfigCore KF5::I18n KF5::KIOCore KF5::KIOWidgets
)

if(BUILD_TESTING)
    include(ECMAddTests)
    find_package(Qt5Test REQUIRED)
    ecm_add_test(../../autotests/paneroimportrulestest.cpp
        LINK_LIBRARIES Qt5::Test PhotoImportData)
endif()

panero_port_ready(PhotoImportData)
panero_port_ready(PhotoImport)

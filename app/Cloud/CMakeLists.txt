# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# Desktop-mounted cloud drives and saved KIO servers. See dev/DECISIONS.md D-015.

set(Cloud_SRCS
    panerocloudutils.cpp
    panerocloud.cpp
    paneroconnectserverdialog.cpp
)

add_library(Cloud STATIC ${Cloud_SRCS})

target_link_libraries(Cloud
    Qt5::Widgets
    KF5::ConfigCore
    KF5::CoreAddons
    KF5::I18n
    KF5::KIOCore
    KF5::KIOWidgets
    KF5::WidgetsAddons
)


if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GIO REQUIRED IMPORTED_TARGET GLOBAL gio-2.0)

    add_library(PaneroSystemCloud STATIC panerosystemcloud.cpp)
    set_target_properties(PaneroSystemCloud PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(PaneroSystemCloud PUBLIC Qt5::Core PkgConfig::GIO)
    target_link_libraries(Cloud PaneroSystemCloud)

    add_library(kio_panerocloud MODULE kio_panerocloud.cpp)
    set_target_properties(kio_panerocloud PROPERTIES PREFIX ""
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins/kf5/kio")
    target_link_libraries(kio_panerocloud PRIVATE PaneroSystemCloud KF5::KIOCore)
    install(TARGETS kio_panerocloud DESTINATION ${PANERO_PRIVATE_PLUGIN_DIR}/kf5/kio)
endif()

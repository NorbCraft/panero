# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# Phones on Windows (D-077 W6). The paths over a phone's files know nothing of Windows, so
# their test runs on Linux, too.

add_library(PaneroPhoneTree STATIC panerophonetree.cpp)
set_target_properties(PaneroPhoneTree PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(PaneroPhoneTree PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PaneroPhoneTree PUBLIC Qt5::Core)
panero_port_ready(PaneroPhoneTree)

if(WIN32)
    add_library(PaneroPhoneWpd STATIC panerophonewpd.cpp)
    set_target_properties(PaneroPhoneWpd PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(PaneroPhoneWpd PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(PaneroPhoneWpd PUBLIC Qt5::Core PRIVATE ole32 oleaut32 uuid)
    panero_port_ready(PaneroPhoneWpd)

    # KIO's mtp:/, as kio-extras has it on Linux
    add_library(kio_panero_mtp MODULE kio_mtp.cpp)
    target_link_libraries(kio_panero_mtp PaneroPhoneTree PaneroPhoneWpd KF5::KIOCore KF5::I18n)
    set_target_properties(kio_panero_mtp PROPERTIES PREFIX "" OUTPUT_NAME mtp LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/kf5/kio)
    install(TARGETS kio_panero_mtp DESTINATION ${KDE_INSTALL_PLUGINDIR}/kf5/kio)
endif()

if(BUILD_TESTING)
    include(ECMAddTests)
    find_package(Qt5Test REQUIRED)
    ecm_add_test(../../../autotests/panerophonetreetest.cpp LINK_LIBRARIES Qt5::Test PaneroPhoneTree)
endif()

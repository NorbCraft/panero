# Panero Player (Phase 27, TOOLS-SPEC §3): a tool plugin on the tool kit, with libmpv.
# Built when libmpv and FFmpeg's libraries are found; loaded on the first audio or video.

# Reading files, the playlist and the kept places: no plugin code, so the tests can link it
add_library(PlayerData STATIC paneromediaprobe.cpp paneromediaplaylist.cpp paneroresumestore.cpp)
set_target_properties(PlayerData PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(PlayerData PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PlayerData PUBLIC Qt5::Gui PRIVATE PaneroSlowPaths PkgConfig::AVMEDIA)

# Trim (MED-3, D-057 M2): the cut copies packets with libavformat, in the helper
# panero-trim, so a damaged video cannot take Panero down
add_library(TrimCut STATIC panerotrimcut.cpp)
set_target_properties(TrimCut PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(TrimCut PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(TrimCut PUBLIC Qt5::Core PRIVATE PkgConfig::AVMEDIA)
add_executable(panero-trim panerotrimhelper.cpp)
target_link_libraries(panero-trim TrimCut Qt5::Core)
install(TARGETS panero-trim DESTINATION ${KDE_INSTALL_LIBEXECDIR}/panero)

add_library(panero_player MODULE
    paneroplayertool.cpp
    paneroplayerwindow.cpp
    paneroplayerembed.cpp
    panerompv.cpp
    paneromediasurface.cpp
    paneroplayertrim.cpp
)
target_compile_definitions(panero_player PRIVATE PANERO_LIBEXEC_DIR="${KDE_INSTALL_FULL_LIBEXECDIR}/panero"
                                                 PANERO_LIBEXEC_FROM_BIN="../${KDE_INSTALL_LIBEXECDIR}/panero")
target_link_libraries(panero_player
    PlayerData
    PaneroSlowPaths
    TrimCut
    ToolKit
    PaneroToolIdentity
    PaneroPopups
    PkgConfig::MPV
    Qt5::Widgets
    Qt5::Concurrent
    KF5::ConfigCore
    KF5::CoreAddons
    KF5::I18n
    KF5::KIOCore
    KF5::KIOGui
    KF5::Service
    KF5::WidgetsAddons
)
set_target_properties(panero_player PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/tools)
install(TARGETS panero_player DESTINATION ${PANERO_PRIVATE_PLUGIN_DIR}/tools)
add_dependencies(panero_player panero-trim)

if(BUILD_TESTING)
    include(ECMAddTests)
    find_package(Qt5Test REQUIRED)
    ecm_add_test(../../autotests/paneroplayerdatatest.cpp
        LINK_LIBRARIES Qt5::Test PlayerData)
    target_compile_definitions(paneroplayerdatatest PRIVATE PANERO_FIXTURES_DIR="${CMAKE_BINARY_DIR}/fixtures")
    ecm_add_test(../../autotests/panerotrimcuttest.cpp
        LINK_LIBRARIES Qt5::Test TrimCut)
    target_compile_definitions(panerotrimcuttest PRIVATE PANERO_FIXTURES_DIR="${CMAKE_BINARY_DIR}/fixtures" PANERO_TRIM_HELPER="$<TARGET_FILE:panero-trim>")
endif()

# port-ready code (D-056); paneromediaprobe.cpp includes FFmpeg's C headers, panerompv.cpp libmpv's
panero_port_ready(PlayerData)
panero_port_ready(TrimCut)
panero_port_ready(panero-trim)
panero_port_ready(panero_player)

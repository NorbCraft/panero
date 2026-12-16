# Panero Player (Phase 27, TOOLS-SPEC §3): a tool plugin on the tool kit, with libmpv.
# Built when libmpv and FFmpeg's libraries are found; loaded on the first audio or video.

# Reading files, the playlist and the kept places: no plugin code, so the tests can link it
add_library(PlayerData STATIC paneromediaprobe.cpp paneromediaplaylist.cpp paneroresumestore.cpp)
set_target_properties(PlayerData PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(PlayerData PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PlayerData PUBLIC Qt5::Gui PRIVATE PkgConfig::AVMEDIA)

if(BUILD_TESTING)
    include(ECMAddTests)
    find_package(Qt5Test REQUIRED)
    ecm_add_test(../../autotests/paneroplayerdatatest.cpp
        LINK_LIBRARIES Qt5::Test PlayerData)
    target_compile_definitions(paneroplayerdatatest PRIVATE PANERO_FIXTURES_DIR="${CMAKE_BINARY_DIR}/fixtures")
endif()

# port-ready code (D-056); paneromediaprobe.cpp includes FFmpeg's C headers
panero_port_ready(PlayerData)

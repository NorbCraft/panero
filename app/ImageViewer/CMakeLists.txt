# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later

add_library(ImageViewerData STATIC paneroimagedecoder.cpp)
target_link_libraries(ImageViewerData
    PUBLIC Qt5::Gui
    PRIVATE Qt5::Concurrent KF5::I18n PaneroSlowPaths PaneroCloudFiles
)

add_library(ImageViewer STATIC paneroimagecanvas.cpp paneroimageviewer.cpp panerothumbstrip.cpp)
target_link_libraries(ImageViewer PUBLIC Qt5::Widgets ImageViewerData PRIVATE KF5::ConfigCore KF5::I18n Qt5::Concurrent)

if(UNIX AND NOT APPLE)
    find_package(XCB QUIET COMPONENTS XCB)
    if(TARGET XCB::XCB)
        target_link_libraries(ImageViewer PRIVATE XCB::XCB)
        target_compile_definitions(ImageViewer PRIVATE PANERO_HAVE_VIEWER_XCB)
    endif()
endif()

install(FILES io.github.norbcraft.panero.imageviewer.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES ../icons/panero/panero-image-viewer.svg
    DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps
    RENAME io.github.norbcraft.panero.imageviewer.svg)

if(BUILD_TESTING)
    add_executable(imageviewer-harness harness/main.cpp harness/fixtures.cpp)
    target_link_libraries(imageviewer-harness ImageViewer Qt5::Concurrent KF5::I18n)
endif()

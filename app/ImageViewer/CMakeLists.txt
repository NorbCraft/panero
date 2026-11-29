# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later

add_library(ImageViewerData STATIC paneroimagedecoder.cpp)
target_link_libraries(ImageViewerData
    PUBLIC Qt5::Gui
    PRIVATE Qt5::Concurrent KF5::I18n PaneroSlowPaths PaneroCloudFiles
)

add_library(ImageViewer STATIC paneroimagecanvas.cpp)
target_link_libraries(ImageViewer PUBLIC Qt5::Widgets ImageViewerData)

if(BUILD_TESTING)
    add_executable(imageviewer-harness harness/main.cpp harness/fixtures.cpp)
    target_link_libraries(imageviewer-harness ImageViewer Qt5::Concurrent KF5::I18n)
endif()

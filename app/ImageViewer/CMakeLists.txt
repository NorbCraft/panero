# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later

find_package(ZLIB REQUIRED)
add_library(ImageViewerData STATIC paneroimagedecoder.cpp paneroimagemetadata.cpp paneroapng.cpp paneroeditrecipe.cpp paneroimagesaver.cpp
    paneroviewersession.cpp paneroeditsession.cpp panerorenderengine.cpp)
target_link_libraries(ImageViewerData
    PUBLIC Qt5::Gui
    PRIVATE Qt5::Concurrent KF5::I18n PaneroSlowPaths PaneroCloudFiles ZLIB::ZLIB
)

find_package(exiv2 CONFIG QUIET)
if(TARGET Exiv2::exiv2lib)
    set(panero_exiv2_target Exiv2::exiv2lib)
elseif(TARGET exiv2lib)
    set(panero_exiv2_target exiv2lib)
elseif(UNIX AND NOT APPLE)
    message(FATAL_ERROR "Install libexiv2-dev to build Panero's image metadata support.")
endif()
if(panero_exiv2_target)
    target_link_libraries(ImageViewerData PRIVATE ${panero_exiv2_target})
    target_compile_definitions(ImageViewerData PRIVATE PANERO_HAVE_EXIV2)
    kde_target_enable_exceptions(ImageViewerData PRIVATE)
endif()

add_library(ImageViewer STATIC paneroimagecanvas.cpp paneroimageviewer.cpp panerothumbstrip.cpp paneroimageinfo.cpp
    paneroviewertoolbar.cpp paneroeditorpanel.cpp paneroimagevieweredit.cpp)
target_link_libraries(ImageViewer PUBLIC Qt5::Widgets ImageViewerData PRIVATE KF5::ConfigCore KF5::I18n KF5::KIOWidgets Qt5::Concurrent)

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
    add_executable(imageviewer-harness harness/main.cpp harness/fixtures.cpp harness/bench.cpp)
    target_link_libraries(imageviewer-harness ImageViewer Qt5::Concurrent KF5::I18n)
    if(panero_exiv2_target)
        include(ECMAddTests)
        find_package(Qt5Test REQUIRED)
        ecm_add_test(../../autotests/paneroimagemetadatatest.cpp
            LINK_LIBRARIES Qt5::Test ImageViewerData ${panero_exiv2_target})
        kde_target_enable_exceptions(paneroimagemetadatatest PRIVATE)
        ecm_add_test(../../autotests/paneroimageedittest.cpp
            LINK_LIBRARIES Qt5::Test ImageViewerData ${panero_exiv2_target})
        kde_target_enable_exceptions(paneroimageedittest PRIVATE)
    endif()
endif()

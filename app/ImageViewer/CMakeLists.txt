# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later

find_package(ZLIB REQUIRED)
add_library(ImageViewerData STATIC paneroimagedecoder.cpp paneroimagemetadata.cpp paneroapng.cpp paneroeditrecipe.cpp paneroimagesaver.cpp
    paneroimagerotate.cpp panerothumbnailcache.cpp paneroviewersession.cpp paneroeditsession.cpp panerorenderengine.cpp)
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

# Lossless JPEG rotation (D-036 Q11). TurboJPEG is linked statically and its
# symbols stay hidden: the package needs no extra runtime library (D-037), and
# its copy of libjpeg cannot clash with the system one Qt's JPEG plugin loads.
find_path(TURBOJPEG_INCLUDE_DIR turbojpeg.h)
find_library(TURBOJPEG_STATIC_LIBRARY NAMES libturbojpeg.a turbojpeg-static)
if(TURBOJPEG_INCLUDE_DIR AND TURBOJPEG_STATIC_LIBRARY)
    target_include_directories(ImageViewerData SYSTEM PRIVATE ${TURBOJPEG_INCLUDE_DIR})
    target_link_libraries(ImageViewerData PRIVATE ${TURBOJPEG_STATIC_LIBRARY})
    target_compile_definitions(ImageViewerData PRIVATE PANERO_HAVE_TURBOJPEG)
    if(UNIX AND NOT APPLE)
        target_link_options(ImageViewerData INTERFACE "LINKER:--exclude-libs,libturbojpeg.a")
    endif()
elseif(UNIX AND NOT APPLE)
    message(FATAL_ERROR "Install libturbojpeg0-dev (or run dev/scripts/local-sdk.sh) to build lossless JPEG rotation.")
endif()

add_library(ImageViewer STATIC paneromockups.cpp paneroimagecanvas.cpp paneroimageviewer.cpp panerothumbstrip.cpp paneroimageinfo.cpp
    paneroviewertoolbar.cpp paneroviewerchrome.cpp paneroeditwidgets.cpp paneroeditorpanel.cpp paneroimagevieweredit.cpp
    paneroprintmode.cpp paneroprintsavedialog.cpp)
target_link_libraries(ImageViewer PUBLIC Qt5::Widgets ImageViewerData PRIVATE Print PaneroSlowPaths Qt5::PrintSupport KF5::ConfigCore KF5::I18n KF5::KIOWidgets KF5::WidgetsAddons Qt5::Concurrent)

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
# Raster sizes as for Panero's icon (dev/scripts/render-icons.sh).
foreach(size 16 22 24 32 48 64 128 256)
    install(FILES ../icons/panero/${size}-apps-io.github.norbcraft.panero.imageviewer.png
        DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/${size}x${size}/apps
        RENAME io.github.norbcraft.panero.imageviewer.png)
endforeach()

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
        ecm_add_test(../../autotests/paneroimagerotatetest.cpp
            LINK_LIBRARIES Qt5::Test ImageViewerData ${panero_exiv2_target})
        kde_target_enable_exceptions(paneroimagerotatetest PRIVATE)
    endif()
endif()

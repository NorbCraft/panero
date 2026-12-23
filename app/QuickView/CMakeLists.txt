# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# Quick View (D-022): the other panel as a viewer of the current item.

# file reading and parsing (worker threads, unit-tested)
add_library(QuickViewData STATIC paneroquickviewdata.cpp)
target_link_libraries(QuickViewData PUBLIC Qt5::Core Qt5::Gui KF5::Archive KF5::Codecs ToolKitData)
# PDF pages come from Panero PDF's engine (PaneroPageRenderer): no Poppler here;
# audio and video from Panero Player's (PaneroMediaProvider): no libmpv or FFmpeg here

add_library(QuickView STATIC
    paneroquickview.cpp
    paneroquickviewwidgets.cpp
    paneroquickviewcontroller.cpp
    paneroquickviewpane.cpp
)
target_link_libraries(QuickView
    QuickViewData
    ImageViewer
    PaneroSlowPaths
    PaneroCloudFiles
    Panel
    Tools
    ToolKit
    Qt5::Widgets
    Qt5::Concurrent
    KF5::CoreAddons
    KF5::I18n
    KF5::KIOCore
    KF5::WidgetsAddons
    KF5::XmlGui
)
if(KF5SyntaxHighlighting_FOUND)
    target_link_libraries(QuickView KF5::SyntaxHighlighting)
    target_compile_definitions(QuickView PRIVATE PANERO_HAVE_SYNTAX)
endif()

# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(QuickViewData)
panero_port_ready(QuickView)

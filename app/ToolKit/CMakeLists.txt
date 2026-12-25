# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# The tool kit (D-055, TOOLS-SPEC §1.2): the parts every Panero tool builds on.
# Static and position-independent: linked into the program and into each tool plugin.

# Without widgets: the file session (the files a tool shows, marks, removals), the safe
# writer, putting new files in place, the original kept in the Trash, the actions for the file type (FM-1),
# unsaved work kept for the next start, and what the desktop is asked not to do meanwhile
add_library(ToolKitData STATIC panerofilesession.cpp paneroaccess.cpp panerosafewriter.cpp paneronewfiles.cpp panerotrashcopy.cpp panerorecyclebin.cpp panerotypeactions.cpp paneromarkdown.cpp
    paneroinhibit.cpp panerounsaved.cpp)
set_target_properties(ToolKitData PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(ToolKitData PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolKitData PUBLIC Qt5::Core PRIVATE KF5::I18n KF5::KIOCore)
if(WIN32)
    # what only an administrator may change (D-077 W12)
    target_sources(ToolKitData PRIVATE ../windows/paneroadminfiles.cpp)
    # a file's rights and the user's SID (advapi32), Windows' file operation (shell32, ole32)
    target_link_libraries(ToolKitData PRIVATE advapi32 ole32 shell32 uuid)
else()
    target_link_libraries(ToolKitData PRIVATE Qt5::DBus)
endif()

# Markup (PH-5, DOC-7): the drawn items over a photo or a page, painting them and storing them; no widgets
add_library(ToolKitMarkup STATIC paneromarkup.cpp)
set_target_properties(ToolKitMarkup PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(ToolKitMarkup PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolKitMarkup PUBLIC Qt5::Gui)

# The widgets: header bar, its buttons, the full screen chrome, the strip, the mode bar, full screen, the icons
# Panero's file chooser (columns, thumbnails, Quick View beside them) and Save popup, the media bar (Quick View, Photos, Player), the tool tiles and colour swatches of a drawing panel, the window with documents as tabs
# and formatted Markdown (Quick View, Text)
add_library(ToolKit STATIC panerobar.cpp panerotoolheader.cpp panerotoolchrome.cpp panerostrip.cpp paneromodebar.cpp panerofullscreen.cpp panerotoolicons.cpp
    panerofilechooser.cpp panerochooserplaces.cpp panerofolderlist.cpp panerofoldertree.cpp paneroplacessource.cpp panerofoldertiles.cpp panerochooserpreview.cpp panerosavepopup.cpp paneromediabar.cpp panerotooltiles.cpp panerotabbedwindow.cpp paneropinnedfolders.cpp paneroviewswitch.cpp
    paneromarkdownview.cpp panerorecentfiles.cpp panerostartpage.cpp panerowinopen.cpp)
set_target_properties(ToolKit PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(ToolKit PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ToolKit PUBLIC Qt5::Widgets ToolKitData KF5::KIOWidgets
    PRIVATE KF5::ConfigCore KF5::CoreAddons KF5::I18n KF5::KIOFileWidgets KF5::WidgetsAddons Qt5::Concurrent PaneroSlowPaths PaneroToolIdentity)

if(WIN32)
    target_link_libraries(ToolKit PRIVATE ole32 shell32 shlwapi) # files in other programs
endif()

panero_port_ready(ToolKitData)
panero_port_ready(ToolKitMarkup)
panero_port_ready(ToolKit)

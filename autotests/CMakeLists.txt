# SPDX-License-Identifier: GPL-2.0-or-later
# Panero autotests (upstream Krusader 2.8.1 has none; see dev/DECISIONS.md D-005).
include(ECMAddTests)
find_package(Qt5 ${MIN_QT_VERSION} CONFIG REQUIRED Test)
# app sources compiled into tests ask their questions through PaneroMessage (FM-11)
link_libraries(PaneroPopups)
# files of the source folder: QFINDTESTDATA does not find them in a package build, where
# the paths in the binaries are relative (-ffile-prefix-map)
add_compile_definitions(PANERO_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

ecm_add_test(paneroimporttest.cpp ../app/paneroimport.cpp
    TEST_NAME paneroimporttest
    LINK_LIBRARIES Qt5::Test KF5::ConfigCore KF5::I18n KF5::WidgetsAddons PaneroPopups)
target_include_directories(paneroimporttest PRIVATE ${CMAKE_SOURCE_DIR}/app)

if(NOT WIN32)
    ecm_add_test(panerodefaultprogramstest.cpp ../app/panerodefaultprograms.cpp
        TEST_NAME panerodefaultprogramstest
        LINK_LIBRARIES Qt5::Test KF5::ConfigCore KF5::I18n KF5::Service)
    target_include_directories(panerodefaultprogramstest PRIVATE ${CMAKE_SOURCE_DIR}/app)
endif()

if(NOT WIN32) # (the commands of Linux' mail programs)
    ecm_add_test(panerosendmailcommandtest.cpp ../app/panerosendmailcommand.cpp
        TEST_NAME panerosendmailcommandtest
        LINK_LIBRARIES Qt5::Test Qt5::Core KF5::CoreAddons)
    target_include_directories(panerosendmailcommandtest PRIVATE ${CMAKE_SOURCE_DIR}/app)
endif()

ecm_add_test(commandergesturetest.cpp ../app/Panel/PanelView/commandergesture.cpp
    TEST_NAME commandergesturetest
    LINK_LIBRARIES Qt5::Test Qt5::Core)
target_include_directories(commandergesturetest PRIVATE ${CMAKE_SOURCE_DIR}/app/Panel/PanelView)

ecm_add_test(panerothemetest.cpp ../app/Panel/panerotheme.cpp
    TEST_NAME panerothemetest
    LINK_LIBRARIES Qt5::Test Qt5::Widgets KF5::ConfigCore)
target_include_directories(panerothemetest PRIVATE ${CMAKE_SOURCE_DIR}/app/Panel ${CMAKE_SOURCE_DIR}/app)

ecm_add_test(paneroduplicatestest.cpp
    TEST_NAME paneroduplicatestest
    LINK_LIBRARIES Qt5::Test Qt5::Core PaneroDuplicates)
target_include_directories(paneroduplicatestest PRIVATE ${CMAKE_SOURCE_DIR}/app/FileSystem)

ecm_add_test(panerospacetest.cpp
    TEST_NAME panerospacetest
    LINK_LIBRARIES Qt5::Test Qt5::Core PaneroSpace)
target_include_directories(panerospacetest PRIVATE ${CMAKE_SOURCE_DIR}/app/DiskUsage)

ecm_add_test(panerosearchtest.cpp
    TEST_NAME panerosearchtest
    LINK_LIBRARIES Qt5::Test Qt5::Core PaneroSearch PaneroDesktopIndex)
target_include_directories(panerosearchtest PRIVATE ${CMAKE_SOURCE_DIR}/app/Search)

ecm_add_test(panerofilefactstest.cpp
    TEST_NAME panerofilefactstest
    LINK_LIBRARIES Qt5::Test Qt5::Gui PaneroFileFacts)
target_include_directories(panerofilefactstest PRIVATE ${CMAKE_SOURCE_DIR}/app/FileSystem)

ecm_add_test(panerorecentlisttest.cpp
    TEST_NAME panerorecentlisttest
    LINK_LIBRARIES Qt5::Test Qt5::Core PaneroRecentList)
target_include_directories(panerorecentlisttest PRIVATE ${CMAKE_SOURCE_DIR}/app/FileSystem)

ecm_add_test(paneropathstest.cpp
    TEST_NAME paneropathstest
    LINK_LIBRARIES Qt5::Test Qt5::Core PaneroSlowPaths)
target_include_directories(paneropathstest PRIVATE ${CMAKE_SOURCE_DIR}/app/FileSystem)

ecm_add_test(panerofoldertreetest.cpp
    TEST_NAME panerofoldertreetest
    LINK_LIBRARIES ToolKit PaneroSlowPaths Qt5::Test)
target_include_directories(panerofoldertreetest PRIVATE ${CMAKE_SOURCE_DIR}/app/ToolKit ${CMAKE_SOURCE_DIR}/app/FileSystem)

if(NOT WIN32)
    ecm_add_test(panerogiolistingtest.cpp
        TEST_NAME panerogiolistingtest
        LINK_LIBRARIES Qt5::Test Qt5::Core PaneroSlowPaths)
    target_include_directories(panerogiolistingtest PRIVATE ${CMAKE_SOURCE_DIR}/app/FileSystem)
endif()

if(NOT WIN32)
    ecm_add_test(paneroportaldragtest.cpp ../app/Panel/paneroportaldrag.cpp ../app/panerodocumentportal.cpp
        TEST_NAME paneroportaldragtest
        LINK_LIBRARIES Qt5::Test Qt5::Core Qt5::DBus Qt5::Concurrent)
    target_include_directories(paneroportaldragtest PRIVATE ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/Panel)
endif()

if(NOT WIN32) # Cloud is not offered on Windows (rclone mount needs FUSE)
# Cloud backend (rclone / KIO servers). The mount test needs rclone in PATH and
# /dev/fuse; it skips otherwise. All state lives in temporary HOME/XDG dirs.
ecm_add_test(panerocloudtest.cpp ../app/paneropackageinstaller.cpp
    TEST_NAME panerocloudtest
    LINK_LIBRARIES Qt5::Test Qt5::DBus Qt5::Concurrent Cloud)
target_include_directories(panerocloudtest PRIVATE ${CMAKE_SOURCE_DIR}/app/Cloud ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/FileSystem)

# Security/integration tests of the cloud feature: skipped unless run through
# dev/scripts/cloud-security-test.sh (private D-Bus session and keyring, temp HOME).
ecm_add_test(panerocloudsecuritytest.cpp ../app/paneropackageinstaller.cpp
    TEST_NAME panerocloudsecuritytest
    LINK_LIBRARIES Qt5::Test Qt5::DBus Qt5::Network Cloud)
target_include_directories(panerocloudsecuritytest PRIVATE ${CMAKE_SOURCE_DIR}/app/Cloud ${CMAKE_SOURCE_DIR}/app)
add_dependencies(panerocloudsecuritytest panero-cloud-key)

# Folders kept on this device, uploads at the end, drives that drop out: the same way.
ecm_add_test(panerocloudofflinetest.cpp ../app/paneropackageinstaller.cpp
    TEST_NAME panerocloudofflinetest
    LINK_LIBRARIES Qt5::Test Qt5::DBus Qt5::Network Cloud)
target_include_directories(panerocloudofflinetest PRIVATE ${CMAKE_SOURCE_DIR}/app/Cloud ${CMAKE_SOURCE_DIR}/app)
add_dependencies(panerocloudofflinetest panero-cloud-key)
endif()

# Which mounts get a drive button (D-019): pure classification of mount table entries.
ecm_add_test(panerodrivestest.cpp ../app/GUI/panerodrivefilter.cpp
    TEST_NAME panerodrivestest
    LINK_LIBRARIES PaneroSlowPaths Qt5::Test Qt5::Core KF5::I18n)
target_include_directories(panerodrivestest PRIVATE ${CMAKE_SOURCE_DIR}/app/GUI)

# Multi-Rename rules (D-019): Total Commander style patterns, search & replace, conflicts, order.
ecm_add_test(paneromultirenametest.cpp ../app/Dialogs/paneromultirenamerules.cpp
    TEST_NAME paneromultirenametest
    LINK_LIBRARIES Qt5::Test Qt5::Core)
target_include_directories(paneromultirenametest PRIVATE ${CMAKE_SOURCE_DIR}/app/Dialogs)

# Windows cloud folders (D-020): placeholder detection, badges, pin actions, sync folder discovery.
ecm_add_test(panerocloudfilestest.cpp
    TEST_NAME panerocloudfilestest
    LINK_LIBRARIES Qt5::Test Qt5::Gui PaneroCloudFiles)
target_include_directories(panerocloudfilestest PRIVATE ${CMAKE_SOURCE_DIR}/app/FileSystem)
set_tests_properties(panerocloudfilestest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Undo for file operations and the Windows Recycle Bin records (D-022). No D-Bus, temporary HOME/XDG.
ecm_add_test(panerojobstest.cpp ../app/JobMan/paneroundo.cpp ../app/JobMan/panerorecyclejob.cpp
    TEST_NAME panerojobstest
    LINK_LIBRARIES Qt5::Test Qt5::Widgets KF5::KIOWidgets KF5::I18n KF5::WidgetsAddons ToolKitData)
target_include_directories(panerojobstest PRIVATE ${CMAKE_SOURCE_DIR}/app/JobMan ${CMAKE_SOURCE_DIR}/app)
set_tests_properties(panerojobstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Quick View (D-022): classification, encodings, EXIF, folder sizes, archives, PDF, hex.
ecm_add_test(paneroquickviewtest.cpp
    TEST_NAME paneroquickviewtest
    LINK_LIBRARIES Qt5::Test Qt5::Gui KF5::Archive QuickViewData)
target_include_directories(paneroquickviewtest PRIVATE ${CMAKE_SOURCE_DIR}/app/QuickView)
set_tests_properties(paneroquickviewtest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(percentalsplittertest.cpp ../app/Dialogs/percentalsplitter.cpp
    TEST_NAME percentalsplittertest
    LINK_LIBRARIES Qt5::Test Qt5::Widgets)
target_include_directories(percentalsplittertest PRIVATE ${CMAKE_SOURCE_DIR}/app/Dialogs)

# Panero's look (D-024): file icon layer (Papirus), default icon theme, bundled
# font, and the guard against Qt platform themes (qt5ct) changing the look.
ecm_add_test(paneroappearancetest.cpp ../app/Panel/paneroappearance.cpp ../app/Panel/panerostyle.cpp ../app/Panel/panerotheme.cpp
    ../app/Panel/paneroiconthemes.cpp
    TEST_NAME paneroappearancetest
    LINK_LIBRARIES Qt5::Test Qt5::Widgets Qt5::DBus KF5::ConfigCore KF5::I18n)
target_include_directories(paneroappearancetest PRIVATE ${CMAKE_SOURCE_DIR}/app/Panel ${CMAKE_SOURCE_DIR}/app)
if(PANERO_FONTS_DIR)
    target_compile_definitions(paneroappearancetest PRIVATE PANERO_TEST_FONTS_DIR="${PANERO_FONTS_DIR}")
endif()

# What's New (D-024): version order, sections of app/panero-whatsnew.md, shown only after an update.
ecm_add_test(panerowhatsnewtest.cpp ../app/Help/panerowhatsnewnotes.cpp
    TEST_NAME panerowhatsnewtest
    LINK_LIBRARIES Qt5::Test Qt5::Core)
target_include_directories(panerowhatsnewtest PRIVATE ${CMAKE_SOURCE_DIR}/app/Help)
target_compile_definitions(panerowhatsnewtest PRIVATE PANERO_WHATSNEW_FILE="${CMAKE_SOURCE_DIR}/app/panero-whatsnew.md")

# Settings export / import (D-024): archive content and the checks of an import
# (path traversal, absolute paths, links, unexpected names). Temporary folders only.
ecm_add_test(panerosettingsarchivetest.cpp ../app/Help/panerosettingsarchive.cpp
    TEST_NAME panerosettingsarchivetest
    LINK_LIBRARIES Qt5::Test Qt5::Core KF5::Archive KF5::I18n ToolKitData)
target_include_directories(panerosettingsarchivetest PRIVATE ${CMAKE_SOURCE_DIR}/app/Help)

# Tool kit: writing a file in place (stage, verify, rename over the original).
ecm_add_test(panerosafewritertest.cpp
    TEST_NAME panerosafewritertest
    LINK_LIBRARIES ToolKitData Qt5::Test)

# Windows: what stands in for the session bus.
if(WIN32)
    ecm_add_test(paneropipetest.cpp ../app/windows/paneropipe.cpp
        TEST_NAME paneropipetest
        LINK_LIBRARIES Qt5::Network Qt5::Concurrent Qt5::Test)

    # what only an administrator may change (D-077 W12)
    ecm_add_test(paneroadminfilestest.cpp ../app/TextTool/panerotextwriter.cpp
        TEST_NAME paneroadminfilestest
        LINK_LIBRARIES ToolKitData KF5::Archive KF5::I18n Qt5::Test advapi32)
endif()

# Installing a missing program through PackageKit, with a stand-in for it.
if(NOT WIN32)
    ecm_add_test(paneropackageinstallertest.cpp ../app/paneropackageinstaller.cpp
        TEST_NAME paneropackageinstallertest
        LINK_LIBRARIES KF5::I18n Qt5::DBus Qt5::Test Qt5::Widgets)
    set_tests_properties(paneropackageinstallertest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# Tool kit: unsaved work kept for the next start (review 3-8).
ecm_add_test(panerounsavedtest.cpp
    TEST_NAME panerounsavedtest
    LINK_LIBRARIES ToolKitData Qt5::Test)

# Tool kit: a path being typed stays when the places change.
ecm_add_test(paneropathbartest.cpp
    TEST_NAME paneropathbartest
    LINK_LIBRARIES ToolKit KF5::KIOFileWidgets Qt5::Test)

# Tool kit: the bars in narrow windows.
ecm_add_test(panerobartest.cpp
    TEST_NAME panerobartest
    LINK_LIBRARIES ToolKit Qt5::Test)
set_tests_properties(panerobartest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Tool kit: the bar below a film; a Markdown text's links.
ecm_add_test(paneromediabartest.cpp
    TEST_NAME paneromediabartest
    LINK_LIBRARIES ToolKit Qt5::Test)
ecm_add_test(paneromarkdownviewtest.cpp
    TEST_NAME paneromarkdownviewtest
    LINK_LIBRARIES ToolKit Qt5::Test)
set_tests_properties(paneromediabartest paneromarkdownviewtest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Tool kit: the strip of thumbnails.
ecm_add_test(panerostriptest.cpp
    TEST_NAME panerostriptest
    LINK_LIBRARIES ToolKit Qt5::Test)
set_tests_properties(panerostriptest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Tool kit: putting finished new files in place, with the files they replace in the Trash.
ecm_add_test(paneronewfilestest.cpp
    TEST_NAME paneronewfilestest
    LINK_LIBRARIES ToolKitData Qt5::Test Qt5::Widgets)
set_tests_properties(paneronewfilestest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Panero Text: writing a text (whole or not at all, only what was typed).
if(NOT WIN32) # (a full disk is made with setrlimit)
    ecm_add_test(panerotextwritertest.cpp ../app/TextTool/panerotextwriter.cpp
        TEST_NAME panerotextwritertest
        LINK_LIBRARIES ToolKitData KF5::Archive KF5::I18n Qt5::Test)
endif()

# Tool kit: markup (PH-5): units, hit tests, painting, storing.
ecm_add_test(paneromarkuptest.cpp
    TEST_NAME paneromarkuptest
    LINK_LIBRARIES ToolKitMarkup Qt5::Test)

# Tool kit: the file session (marks, deletion, return to the panel); Photos: edit history.
ecm_add_test(panerofilesessiontest.cpp
    TEST_NAME panerofilesessiontest
    LINK_LIBRARIES ToolKitData ImageViewerData Qt5::Test)

# Image Viewer (D-023): orientation, memory budget, deferred reads, prefetch reuse and stale selections.
ecm_add_test(paneroimagedecodertest.cpp ../app/ImageViewer/harness/fixtures.cpp
    TEST_NAME paneroimagedecodertest
    LINK_LIBRARIES ImageViewerData Qt5::Test)

# Checksums without md5sum and the like (Windows): the same lines as those programs write.
ecm_add_test(panerohashtest.cpp ../app/Dialogs/panerohash.cpp
    TEST_NAME panerohashtest
    LINK_LIBRARIES KF5::I18n Qt5::Test)
if(WIN32)
    target_link_libraries(panerohashtest bcrypt)
endif()

# The panels' thumbnails by Panero's own tools (Windows has no KDE thumbnail programs).
ecm_add_test(panerothumbnailjobtest.cpp
    TEST_NAME panerothumbnailjobtest
    LINK_LIBRARIES ImageViewerData Qt5::Widgets Qt5::Test)
target_compile_definitions(panerothumbnailjobtest PRIVATE PANERO_TEST_FILES="${CMAKE_SOURCE_DIR}/dev/windows/test-files")
set_tests_properties(panerothumbnailjobtest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Packing (Phase 25A): cancelled or failed packing leaves nothing, an existing archive
# stays untouched until the new one is complete. Runs zip and tar on temporary folders.
ecm_add_test(paneropacktest.cpp ../app/krservices.cpp ../app/Archive/krarchandler.cpp
    ../app/Archive/kr7zencryptionchecker.cpp ../plugins/krarc/krarcbasemanager.cpp ../plugins/krarc/krlinecountingprocess.cpp
    TEST_NAME paneropacktest
    LINK_LIBRARIES PaneroSlowPaths ToolKitData Qt5::Concurrent Qt5::DBus Qt5::Test Qt5::Widgets KF5::Archive KF5::ConfigCore KF5::I18n KF5::KIOCore KF5::KIOWidgets KF5::WidgetsAddons)
target_include_directories(paneropacktest PRIVATE ${CMAKE_SOURCE_DIR}/app)
set_tests_properties(paneropacktest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Archives opened as folders: the krarc worker itself, with a home and a session bus of its own
set(krarctest_SRCS panerokrarctest.cpp)
if(WIN32)
    list(APPEND krarctest_SRCS ../app/windows/paneropipe.cpp)
endif()
ecm_add_test(${krarctest_SRCS}
    TEST_NAME panerokrarctest
    LINK_LIBRARIES Qt5::DBus Qt5::Test KF5::CoreAddons KF5::KIOCore)
target_compile_definitions(panerokrarctest PRIVATE KRARC_PLUGINS="${CMAKE_BINARY_DIR}/plugins")
add_dependencies(panerokrarctest kio_krarc)
if(WIN32)
    target_link_libraries(panerokrarctest Qt5::Network)
endif()

if(NOT WIN32)
# File names in shell commands: user actions, the command line (review 8-13)
ecm_add_test(paneroshellquotetest.cpp ../app/krservices.cpp ../plugins/krarc/krarcbasemanager.cpp ../plugins/krarc/krlinecountingprocess.cpp
    TEST_NAME paneroshellquotetest
    LINK_LIBRARIES PaneroSlowPaths Qt5::Test Qt5::Widgets KF5::Archive KF5::ConfigCore KF5::CoreAddons KF5::I18n KF5::KIOCore KF5::KIOWidgets KF5::WidgetsAddons)
target_include_directories(paneroshellquotetest PRIVATE ${CMAKE_SOURCE_DIR}/app)
endif()

# The commands of user actions and of the command line, run by the system's own shell
ecm_add_test(panerocommandtest.cpp ../app/UserAction/panerocommand.cpp ../app/krservices.cpp ../plugins/krarc/krarcbasemanager.cpp ../plugins/krarc/krlinecountingprocess.cpp
    TEST_NAME panerocommandtest
    LINK_LIBRARIES PaneroSlowPaths Qt5::Test Qt5::Widgets KF5::Archive KF5::ConfigCore KF5::CoreAddons KF5::I18n KF5::KIOCore KF5::KIOWidgets KF5::WidgetsAddons)
target_include_directories(panerocommandtest PRIVATE ${CMAKE_SOURCE_DIR}/app)

# The operations journal (Phase 25A, D-057 C1): interrupted operations and their partial files.
ecm_add_test(paneroopjournaltest.cpp ../app/JobMan/paneroopjournal.cpp
    TEST_NAME paneroopjournaltest
    LINK_LIBRARIES Qt5::Test Qt5::Concurrent KF5::CoreAddons ToolKitData)
target_include_directories(paneroopjournaltest PRIVATE ${CMAKE_SOURCE_DIR}/app/JobMan)

# Multi-Rename's batch: a step that fails, old names that cannot come back, hidden names.
ecm_add_test(panerorenamebatchtest.cpp ../app/Dialogs/panerorenamebatch.cpp ../app/JobMan/paneroopjournal.cpp
    TEST_NAME panerorenamebatchtest
    LINK_LIBRARIES Qt5::Test Qt5::Concurrent Qt5::Widgets KF5::CoreAddons KF5::I18n KF5::KIOCore)
set_tests_properties(panerorenamebatchtest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Panero's pop-ups (Phase 25A, FM-11): KMessageBox's answers in Panero's design.
ecm_add_test(paneropopuptest.cpp
    TEST_NAME paneropopuptest
    LINK_LIBRARIES Qt5::Test Qt5::Widgets PaneroPopups)
target_include_directories(paneropopuptest PRIVATE ${CMAKE_SOURCE_DIR}/app)
set_tests_properties(paneropopuptest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Tools as plugins (Phase 25A, D-055): loading on first use, the tool service, identity.
ecm_add_test(panerotoolstest.cpp
    TEST_NAME panerotoolstest
    LINK_LIBRARIES Qt5::Test Qt5::Widgets Tools)
target_include_directories(panerotoolstest PRIVATE ${CMAKE_SOURCE_DIR}/app)
target_compile_definitions(panerotoolstest PRIVATE PANERO_TEST_TOOL_DIR="${CMAKE_BINARY_DIR}/bin" PANERO_PLUGIN_SUFFIX="${CMAKE_SHARED_MODULE_SUFFIX}")
add_dependencies(panerotoolstest panero_test)
set_tests_properties(panerotoolstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

if(NOT WIN32)
# Other programs' Open and Save dialogs (FM-8): the portal's requests and answers, and
# portals.conf (temporary XDG folders only)
ecm_add_test(paneroportaldialogtest.cpp
    TEST_NAME paneroportaldialogtest
    LINK_LIBRARIES Qt5::Test Qt5::Core Qt5::DBus PaneroPortalCore)
endif()

if(NOT WIN32)
# Not a test: the terminal of dev/scripts/gui-main-window-test.sh, instead of Konsole's part
add_library(panero_fake_terminal MODULE faketerminalpart.cpp)
target_link_libraries(panero_fake_terminal KF5::Parts KF5::CoreAddons)
set_target_properties(panero_fake_terminal PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/autotests)
endif()

# A test that skipped everything (no rclone, no FFmpeg …) is "Skipped" in ctest's list, not
# "Passed": the two that passed are QtTest's own first and last step (review 9-1)
get_property(_panero_tests DIRECTORY PROPERTY TESTS)
set_tests_properties(${_panero_tests} PROPERTIES
    SKIP_REGULAR_EXPRESSION "Totals: [12] passed, 0 failed, [1-9][0-9]* skipped")

# No test opens a window on the desktop of whoever runs them (it would also want the keys)
get_property(panero_tests DIRECTORY PROPERTY TESTS)
foreach(test ${panero_tests})
    get_test_property(${test} ENVIRONMENT panero_env)
    if(NOT panero_env MATCHES "QT_QPA_PLATFORM")
        set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
    if(WIN32) # (this platform of Qt's does not look there by itself: every text was empty)
        set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT "QT_QPA_FONTDIR=C:/Windows/Fonts")
    endif()
endforeach()

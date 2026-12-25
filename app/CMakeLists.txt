# Panero's pop-ups (FM-11): every module asks its questions through PaneroMessage
add_library(PaneroPopups STATIC Dialogs/paneropopup.cpp Dialogs/paneromessage.cpp Dialogs/paneropopupparts.cpp Dialogs/panerowindowstyle.cpp)
set_target_properties(PaneroPopups PROPERTIES POSITION_INDEPENDENT_CODE ON) # also linked into the tool plugins
target_link_libraries(PaneroPopups Qt5::Widgets KF5::WidgetsAddons KF5::I18n KF5::ConfigCore PaneroSlowPaths)
link_libraries(PaneroPopups)
# Multi-Rename's rules (pure Qt Core): also the names of resized photos (PaneroConvert)
add_library(PaneroRenameRules STATIC Dialogs/paneromultirenamerules.cpp)
set_target_properties(PaneroRenameRules PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(PaneroRenameRules Qt5::Core)

configure_file(krusaderversion.h.cmake ${CMAKE_CURRENT_BINARY_DIR}/krusaderversion.h)

add_subdirectory(ActionMan)
add_subdirectory(Archive)
add_subdirectory(BookMan)
if(NOT WIN32)
    # cloud drives: rclone mounts (FUSE), Secret Service keyring, rc unix sockets
    add_subdirectory(Cloud)
    # other programs' Open and Save dialogs through the desktop portal (FM-8)
    add_subdirectory(Portal)
endif()
add_subdirectory(Dialogs)
add_subdirectory(DiskUsage)
add_subdirectory(FileSystem)
add_subdirectory(Filter)
add_subdirectory(GUI)
add_subdirectory(ToolKit)
add_subdirectory(ImageViewer)
add_subdirectory(Print)
add_subdirectory(Help)
add_subdirectory(Konfigurator)
add_subdirectory(JobMan)
add_subdirectory(Locate)
add_subdirectory(windows/phone)
add_subdirectory(MountMan)
add_subdirectory(Panel)
add_subdirectory(QuickView)
add_subdirectory(Tools)
if(PANERO_HAVE_POPPLER)
    add_subdirectory(PdfTool)
endif()
if(PANERO_HAVE_PLAYER)
    add_subdirectory(Player)
endif()
if(PANERO_HAVE_TEXT)
    add_subdirectory(TextTool)
endif()
add_subdirectory(Search)
add_subdirectory(Splitter)
add_subdirectory(UserAction)
add_subdirectory(resources)

if(SYNCHRONIZER_ENABLED)
    add_subdirectory(Synchronizer)
endif(SYNCHRONIZER_ENABLED)

# Icon themes shipped with Panero: a folder with the themes made by
# dev/scripts/fetch-papirus-icons.sh (Papirus, the default file icons, D-024) and
# dev/scripts/fetch-win11-icons.sh (Win11, D-020); pinned releases, SHA-256 checked.
set(PANERO_ICON_THEMES_DIR "" CACHE PATH "Verified icon themes to ship with Panero (dev/scripts/fetch-papirus-icons.sh / fetch-win11-icons.sh <dir> -> <dir>/icons)")
if(PANERO_ICON_THEMES_DIR)
    if(NOT EXISTS "${PANERO_ICON_THEMES_DIR}/Papirus/index.theme" AND NOT EXISTS "${PANERO_ICON_THEMES_DIR}/Win11/index.theme")
        message(FATAL_ERROR "PANERO_ICON_THEMES_DIR has no Papirus or Win11 theme: ${PANERO_ICON_THEMES_DIR}")
    endif()
    install(DIRECTORY "${PANERO_ICON_THEMES_DIR}/" DESTINATION ${KDE_INSTALL_DATADIR}/panero/icons USE_SOURCE_PERMISSIONS)
    message(STATUS "Shipping icon themes from ${PANERO_ICON_THEMES_DIR}")
endif()

# The Inter typeface, Panero's application font while "Panero style" is on (D-024):
# the folder made by dev/scripts/fetch-inter-font.sh (pinned release, SHA-256 checked).
# Loaded by Panero only (QFontDatabase::addApplicationFont), not installed system-wide.
set(PANERO_FONTS_DIR "" CACHE PATH "Verified fonts to ship with Panero (dev/scripts/fetch-inter-font.sh <dir> -> <dir>/fonts)")
if(PANERO_FONTS_DIR)
    if(NOT EXISTS "${PANERO_FONTS_DIR}/Inter-Regular.ttf")
        message(FATAL_ERROR "PANERO_FONTS_DIR has no Inter-Regular.ttf: ${PANERO_FONTS_DIR}")
    endif()
    install(DIRECTORY "${PANERO_FONTS_DIR}/" DESTINATION ${KDE_INSTALL_DATADIR}/panero/fonts FILES_MATCHING PATTERN "*.ttf")
    message(STATUS "Shipping fonts from ${PANERO_FONTS_DIR}")
endif()

set(krusader_SRCS
    krglobal.cpp
    icon.cpp
    filelisticon.cpp
    actionsbase.cpp
    tabactions.cpp
    kractions.cpp
    paneltabbar.cpp
    panelmanager.cpp
    krservices.cpp
    main.cpp
    paneroinstance.cpp
    panerorunningtools.cpp
    panerosessionend.cpp
    paneroshowfolders.cpp
    krusaderview.cpp
    krusader.cpp
    krslots.cpp
    krdebuglogger.cpp
    paneroimport.cpp
    paneroimageviewerservice.cpp
    paneroviewercontroller.cpp
    panerofileopener.cpp
    paneroprogramtoolhost.cpp
    panerophotorotation.cpp
    panerophotoeditpaste.cpp
    panerosendmail.cpp
    panerosendmailcommand.cpp
    paneromainnotice.cpp
    panerorecent.cpp
    paneroduplicatesview.cpp
    panerotoollist.cpp
    panerospaceview.cpp
    paneronavigation.cpp
    paneroviewmodeaction.cpp
    panerotoolbar.cpp
    paneroonepanel.cpp
    paneropackageinstaller.cpp
)

qt5_add_resources(krusader_RC_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/resources.qrc" )

if(NOT WIN32)
    # Panero as the default file manager (freedesktop.org, D-048 F1)
    list(APPEND krusader_SRCS paneroprogramplaces.cpp panerodefaultfilemanager.cpp panerodefaultprograms.cpp paneroappimage.cpp panerodocumentportal.cpp panerosharelink.cpp)
endif()

if(WIN32)
    # Icon and version resource; WIN32_EXECUTABLE = no console window
    string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" PANERO_FILE_VERSION "${VERSION}")
    string(REPLACE "." "," PANERO_FILE_VERSION "${PANERO_FILE_VERSION}")
    configure_file(windows/panero.rc.in ${CMAKE_CURRENT_BINARY_DIR}/panero.rc @ONLY)
    list(APPEND krusader_SRCS ${CMAKE_CURRENT_BINARY_DIR}/panero.rc windows/paneropipe.cpp windows/paneromapi.cpp windows/panerorestart.cpp)
endif()

add_executable(panero ${krusader_SRCS} ${krusader_RC_SRCS})
if(WIN32)
    set_target_properties(panero PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_libraries(panero Qt5::Network) # named pipes (PaneroPipe)
    # "Panero Photos" and the others for "Open with" and the taskbar
    foreach(entry "photos;Photos" "pdf;PDF" "player;Player" "text;Text")
        list(GET entry 0 PANERO_TOOL)
        list(GET entry 1 PANERO_TOOL_NAME)
        set(PANERO_TOOL_NAME "Panero ${PANERO_TOOL_NAME}")
        configure_file(windows/launcher.rc.in ${CMAKE_CURRENT_BINARY_DIR}/panero-${PANERO_TOOL}.rc @ONLY)
        add_executable(panero-${PANERO_TOOL} WIN32 windows/launcher.cpp ${CMAKE_CURRENT_BINARY_DIR}/panero-${PANERO_TOOL}.rc)
        target_compile_definitions(panero-${PANERO_TOOL} PRIVATE PANERO_TOOL=L"${PANERO_TOOL}")
        target_link_options(panero-${PANERO_TOOL} PRIVATE -municode -static)
        install(TARGETS panero-${PANERO_TOOL} ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
    endforeach()
endif()

target_link_libraries(panero
                      PaneroHelp
                      Tools
                      QuickView
                      Panel
                      PanelView
                      BookMan
                      Dialogs
                      DiskUsage
                      GUI
                      Konfigurator
                      MountMan
                      FileSystem
                      PaneroRecentList
                      PaneroDuplicates
                      PaneroSpace
                      Search
                      Splitter
                      Locate
                      UserAction
                      ActionMan
                      Filter
                      Dialogs
                      GUI
                      Archive
                      JobMan
                      KF5::Notifications
                      KF5::Parts
                      KF5::WindowSystem
                      KF5::Crash
                      Qt5::PrintSupport
                      Qt5::Concurrent
                      # Panero: static libs (GUI, PanelView) use Panel helpers
                      Panel
)

if(NOT WIN32)
    target_link_libraries(panero Cloud PaneroPortalChooser PaneroPortalCore)
endif()

if(SYNCHRONIZER_ENABLED)
    target_link_libraries( panero Synchronizer )
endif(SYNCHRONIZER_ENABLED)

install(TARGETS panero ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(PROGRAMS io.github.norbcraft.panero.desktop
        DESTINATION ${KDE_INSTALL_APPDIR} )
install(FILES paneroui.rc
        DESTINATION ${KDE_INSTALL_KXMLGUI5DIR}/panero)
install(FILES midnight_commander.color
              total_commander.color
              total_commander.keymap
              total_commander.keymap.info
              useraction_examples.xml
              layout.xml
        DESTINATION ${KDE_INSTALL_DATADIR}/panero)
install(FILES io.github.norbcraft.panero.metainfo.xml
        DESTINATION ${KDE_INSTALL_METAINFODIR})
# notice when a file operation kept in the background ends (D-022, Linux)
install(FILES panero.notifyrc DESTINATION ${KDE_INSTALL_KNOTIFY5RCDIR})

# Panero application icon (original artwork, see dev/ICON-PROVENANCE.md)
ecm_install_icons(ICONS
    icons/panero/16-apps-io.github.norbcraft.panero.png
    icons/panero/22-apps-io.github.norbcraft.panero.png
    icons/panero/24-apps-io.github.norbcraft.panero.png
    icons/panero/32-apps-io.github.norbcraft.panero.png
    icons/panero/48-apps-io.github.norbcraft.panero.png
    icons/panero/64-apps-io.github.norbcraft.panero.png
    icons/panero/128-apps-io.github.norbcraft.panero.png
    icons/panero/256-apps-io.github.norbcraft.panero.png
    icons/panero/sc-apps-io.github.norbcraft.panero.svg
    DESTINATION ${KDE_INSTALL_ICONDIR}
    THEME hicolor
)

# "Panero Line" icons (Lucide, ISC): a private set Panero layers over the desktop theme
install(DIRECTORY icons/panero-line/light icons/panero-line/dark
        DESTINATION ${KDE_INSTALL_DATADIR}/panero/icons/panero-line
        FILES_MATCHING PATTERN "*.svg")
if(WIN32)
    install(DIRECTORY icons/windows/panero-line-light icons/windows/panero-line-dark
            DESTINATION ${KDE_INSTALL_DATADIR}/panero/icons)
    # on Linux the package hicolor-icon-theme has the index of these folders
    install(FILES icons/windows/hicolor/index.theme DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor)
endif()

# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(PaneroPopups)
panero_port_ready(panero)

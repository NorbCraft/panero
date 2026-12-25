cmake_minimum_required(VERSION 3.16)

project(panero)

# Panero version (Debian mapping: 0.1.0-preview.1 -> 0.1.0~preview.1-1).
set(VERSION "0.5.1-dev.1")
# Upstream Krusader release this fork is based on (see dev/DECISIONS.md D-001).
# Shown after the version in About and --version during the public beta (D-045 B01);
# empty for 1.0.0 and later stable releases
set(PANERO_RELEASE_LABEL "Beta")
set(KRUSADER_BASE_VERSION "2.8.1")
# Reverse-DNS application identifier derived from the project owner
# (github.com/NorbCraft). Used for the desktop file, metainfo, icon and D-Bus.
set(PANERO_APP_ID "io.github.norbcraft.panero")
set(PANERO_HOMEPAGE "https://github.com/NorbCraft/panero")

# what the packages and the automatic build use; older ones do not compile
set(MIN_QT_VERSION 5.15)
set(MIN_KF_VERSION 5.115)


# ===== Packages =====

find_package(ECM ${MIN_KF_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
set(KDE_COMPILERSETTINGS_LEVEL "5.68")

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
if(WIN32)
    # KDE's settings are for Windows Vista; Panero needs Windows 10 (app/windows/panero.manifest)
    remove_definitions(-DWINVER=0x0600 -D_WIN32_WINNT=0x0600 -D_WIN32_IE=0x0600)
    add_definitions(-DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -D_WIN32_IE=0x0A00)
endif()

include(ECMInstallIcons)
include(ECMAddAppIcon)

include(FeatureSummary)
include(CheckIncludeFiles)

find_package(Qt5 ${MIN_QT_VERSION} CONFIG REQUIRED
  Concurrent
  Core
  Gui
  DBus
  Network
  Widgets
  PrintSupport
  Xml
)

find_package(KF5 ${MIN_KF_VERSION} REQUIRED COMPONENTS
  Archive
  Bookmarks
  Codecs
  Completion
  CoreAddons
  Config
  Crash
  DocTools
  I18n
  IconThemes
  ItemViews
  KIO
  Notifications
  Parts
  Solid
  TextWidgets
  WidgetsAddons
  WindowSystem
  XmlGui
  GuiAddons
)


# Quick View (D-022): optional viewers. Without them Quick View shows file
# information instead (and an Open button).
find_package(KF5SyntaxHighlighting ${MIN_KF_VERSION} CONFIG)
set_package_properties(KF5SyntaxHighlighting PROPERTIES TYPE RECOMMENDED
                       PURPOSE "Quick View: syntax colours for code")
# Quick View plays audio and video with Panero Player's engine (PANERO_PLAYER below)
# Panero PDF (Poppler-Qt5), whose engine also renders Quick View's PDF pages: Linux only
# for now (Windows shows the file information, D-022). The program itself links no Poppler.
option(PANERO_QUICKVIEW_PDF "Panero PDF and Quick View's PDF pages (Poppler-Qt5)" ${UNIX})
if(PANERO_QUICKVIEW_PDF)
    find_package(Poppler COMPONENTS Qt5)
    set_package_properties(Poppler PROPERTIES TYPE RECOMMENDED PURPOSE "Panero PDF and Quick View's PDF pages")
    if(Poppler_Qt5_FOUND)
        set(PANERO_HAVE_POPPLER ON)
    endif()
endif()
add_feature_info("Panero PDF" PANERO_HAVE_POPPLER "Panero PDF and Quick View's PDF pages (Poppler-Qt5)")
# Panero Player (Phase 27, D-055): libmpv plays; FFmpeg's libraries, which libmpv
# brings, read lengths, tags and frames. A plugin: the program links neither.
option(PANERO_PLAYER "Panero Player and Quick View's audio and video (libmpv)" ${UNIX})
if(PANERO_PLAYER)
    find_package(PkgConfig)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(MPV IMPORTED_TARGET mpv)
        pkg_check_modules(AVMEDIA IMPORTED_TARGET libavformat libavcodec libavutil libswscale)
        if(CMAKE_HOST_WIN32 AND TARGET PkgConfig::MPV)
            # MSYS2: what mpv needs names /ucrt64/include, a path that only MSYS2's shell knows
            get_target_property(PANERO_MPV_INCLUDES PkgConfig::MPV INTERFACE_INCLUDE_DIRECTORIES)
            list(FILTER PANERO_MPV_INCLUDES EXCLUDE REGEX "^/ucrt64")
            set_target_properties(PkgConfig::MPV PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${PANERO_MPV_INCLUDES}")
        endif()
    endif()
    if(MPV_FOUND AND AVMEDIA_FOUND)
        set(PANERO_HAVE_PLAYER ON)
    endif()
endif()
add_feature_info("Panero Player" PANERO_HAVE_PLAYER "Panero Player and Quick View's audio and video (libmpv, FFmpeg)")
# Panero Text (Phase 31, TOOLS-SPEC §8.1): Kate's editor component. A plugin: the program
# links no KTextEditor.
option(PANERO_TEXT "Panero Text (KTextEditor)" ${UNIX})
if(PANERO_TEXT)
    find_package(KF5TextEditor ${MIN_KF_VERSION} CONFIG)
    set_package_properties(KF5TextEditor PROPERTIES TYPE RECOMMENDED PURPOSE "Panero Text")
    if(KF5TextEditor_FOUND)
        set(PANERO_HAVE_TEXT ON)
    endif()
endif()
add_feature_info("Panero Text" PANERO_HAVE_TEXT "Panero Text, the editor for text and Markdown (KTextEditor)")
# Other programs' dialogs on Wayland (FM-8): the dialog stays above the program's window
# (xdg-foreign). Without KWayland it is a window of its own there; X11 needs nothing.
if(UNIX AND NOT APPLE)
    find_package(KF5Wayland ${MIN_KF_VERSION} CONFIG)
    set_package_properties(KF5Wayland PROPERTIES TYPE RECOMMENDED PURPOSE "Open and Save dialogs of other programs stay above their window on Wayland")
endif()
add_feature_info("Dialogs above the program on Wayland" KF5Wayland_FOUND "Panero's dialog in other programs is tied to the program's window on Wayland (KWayland)")
# The panel's metadata columns (FM-5): dimensions, duration, pages, artist, album, camera.
# Without KFileMetaData the columns are not offered.
find_package(KF5FileMetaData ${MIN_KF_VERSION} CONFIG)
set_package_properties(KF5FileMetaData PROPERTIES TYPE RECOMMENDED PURPOSE "The panel's metadata columns (FM-5)")
add_feature_info("Metadata columns" KF5FileMetaData_FOUND "Dimensions, Duration, Pages, Artist, Album and Camera in the panel")

# ===== Get GIT revision =====

execute_process(COMMAND git log --pretty=format:%h -n 1
                WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                OUTPUT_VARIABLE GIT_REVISION
                ERROR_QUIET)

# ===== Definitions =====

# Synchronizer is enabled by default, unless disabled from the command line (-DENABLE_SYNCHRONIZER=OFF)
option(ENABLE_SYNCHRONIZER "Enable Synchronizer" ON)

# If an old setting is being used, use the setting that complies with the structure of other Krusader settings.
if(ENABLE_SYNCHRONIZER)
    set(SYNCHRONIZER_ENABLED TRUE)
    add_definitions(-DSYNCHRONIZER_ENABLED)
else()
    set(SYNCHRONIZER_ENABLED FALSE)
endif()

# For security reasons, absolute kdesu path is set at build time and is not configurable.
if(NOT KDESU_PATH)
    if(EXISTS "${KDE_INSTALL_FULL_LIBDIR}/kf5/kdesu")
      # Used by Arch distribution
      set(KDESU_PATH "${KDE_INSTALL_FULL_LIBDIR}/kf5/kdesu")
    else()
      set(KDESU_PATH "${KDE_INSTALL_FULL_LIBEXECDIR_KF5}/kdesu")
    endif()
endif()
add_definitions(-DKDESU_PATH="${KDESU_PATH}")

# Panero installs its own KIO workers (krarc, iso) in a private plugin directory,
# so it can coexist with an installed Krusader without file collisions.
# main.cpp prepends this directory to the Qt plugin search path.
set(PANERO_PRIVATE_PLUGIN_DIR "${KDE_INSTALL_LIBDIR}/panero/plugins")
set(PANERO_FULL_PRIVATE_PLUGIN_DIR "${KDE_INSTALL_FULL_LIBDIR}/panero/plugins")
add_definitions(-DPANERO_PRIVATE_PLUGIN_DIR="${PANERO_FULL_PRIVATE_PLUGIN_DIR}")
add_definitions(-DPANERO_APP_ID="${PANERO_APP_ID}")
message(STATUS "kdesu path has been hard-coded: ${KDESU_PATH}")

add_definitions(${QT_DEFINITIONS} ${KF5_DEFINITIONS})

# ===== Windows build (see dev/windows/README.md, D-015, D-019) =====
if(WIN32)
    # POSIX names MinGW does not provide (uid_t, lstat, S_ISLNK, ...)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${CMAKE_SOURCE_DIR}/app/compat/panero_win32_compat.h>")
    # Plugins live next to the executable (qt.conf), not in a compiled-in path
    add_definitions(-DPANERO_PORTABLE_PLUGINS)
    # Cloud on Windows = the providers' own sync folders (D-020; app/Cloud with
    # rclone + FUSE is Linux only); the section shows while one is connected
    add_definitions(-DPANERO_CLOUD_DEFAULT=true)
else()
    add_definitions(-DPANERO_CLOUD_DEFAULT=true)
endif()
option(PANERO_BUILD_HANDBOOK "Build the DocBook handbook" ${UNIX})

add_definitions(-DKRARC_ENABLED)
add_definitions(-DQT_NO_URL_CAST_FROM_STRING)
# a new kind of job, file or message must be thought of everywhere
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Werror=switch>)

# Port-ready code (D-056, dev/ARCHITECTURE.md section 7, rule 2): Panero's own files
# (panero*.cpp) build without the Qt 5 and KF5 APIs that Qt 6 and KF6 removed.
# Krusader's files keep theirs until upstream's Qt 6 code is merged. Each folder calls
# panero_port_ready(<target>) for its targets; the image viewer follows in Phase 25B.
set(PANERO_PORT_READY_DEFINITIONS QT_DISABLE_DEPRECATED_BEFORE=0x050F00 KF_DISABLE_DEPRECATED_BEFORE_AND_AT=0x057300)
# Exceptions, each changed in a later phase:
# - paneropdfdocument.cpp (the only file with Poppler) includes Poppler-Qt5, whose headers use
#   removed Qt 5 API (the Qt 6 phase uses Poppler-Qt6);
# - paneroshowfolders.cpp sets the X11 user time with KWindowSystem::setUserTime, whose
#   KF5 replacement is QX11Info (Qt 5 only); the Qt 6 phase uses NETWinInfo with Qt 6's
#   QNativeInterface::QX11Application connection.
set(PANERO_PORT_READY_EXCEPTIONS paneropdfdocument.cpp paneroshowfolders.cpp)
function(panero_port_ready target)
    get_target_property(_sources ${target} SOURCES)
    foreach(_source ${_sources})
        get_filename_component(_name "${_source}" NAME)
        if(_name MATCHES "^panero.*\\.cpp$" AND NOT _name IN_LIST PANERO_PORT_READY_EXCEPTIONS)
            set_property(SOURCE "${_source}" APPEND PROPERTY COMPILE_DEFINITIONS ${PANERO_PORT_READY_DEFINITIONS})
        endif()
    endforeach()
endfunction()

# Enable Krarc query, since MIN_KF_VERSION >= 5.23
add_definitions(-DKRARC_QUERY_ENABLED)


# ===== Additional checks =====

if (NOT CMAKE_INSTALL_PREFIX MATCHES "^/usr(/local)?/?$" AND NOT DEFINED KDE_INSTALL_QTPLUGINDIR
        AND NOT DEFINED KDE_INSTALL_USE_QT_SYS_PATHS)
    message(WARNING "CMAKE_INSTALL_PREFIX is not set to a standard location (/usr or /usr/local), \
                     krarc:/ protocol may not work. To force installing plugins into standard location \
                     use -DKDE_INSTALL_USE_QT_SYS_PATHS=true")
endif()


# ===== ACL support =====

check_include_files(attr/libattr.h HAVE_ATTR_LIBATTR_H)
check_include_files(sys/xattr.h HAVE_SYS_XATTR_H)
check_include_files(sys/acl.h HAVE_SYS_ACL_H)
check_include_files(acl/libacl.h HAVE_ACL_LIBACL_H)

if (HAVE_ATTR_LIBATTR_H AND HAVE_SYS_XATTR_H AND HAVE_SYS_ACL_H AND HAVE_ACL_LIBACL_H)
    set(ACL_HEADERS_FOUND TRUE)
endif(HAVE_ATTR_LIBATTR_H AND HAVE_SYS_XATTR_H AND HAVE_SYS_ACL_H AND HAVE_ACL_LIBACL_H)

if (ACL_HEADERS_FOUND)
    find_library(ACL_LIBS NAMES acl)
    find_library(ATTR_LIBS NAMES attr)
endif(ACL_HEADERS_FOUND)

if (ACL_HEADERS_FOUND AND ACL_LIBS AND ATTR_LIBS)
    set(ACL_FOUND TRUE)
    set(ACL_LIBS ${ACL_LIBS} ${ATTR_LIBS})
    message(STATUS "Found ACL support: ${ACL_LIBS}")
    add_definitions(-DHAVE_POSIX_ACL)
endif(ACL_HEADERS_FOUND AND ACL_LIBS AND ATTR_LIBS)


# ===== Compile options =====

if (CMAKE_COMPILER_IS_GNUCXX)
    # Panero: a normal variable, not the cache. Krusader wrote these into the
    # cache with FORCE, so every new configure added them again (and KDE's
    # flags with them) until one compile command no longer fitted into a
    # command line ("posix_spawn: Argument list too long").
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -fno-common -ansi -Wpedantic -Wconversion -Wpointer-arith \
                         -Wcast-qual -Wcast-align -Wwrite-strings -Wsuggest-override -Wfloat-equal \
                         -Woverloaded-virtual -Wundef -Wlogical-op -Wuninitialized -Wredundant-decls -Wnoexcept \
                         -Wnon-virtual-dtor -Wctor-dtor-privacy -Wzero-as-null-pointer-constant")
endif()


# ===== Subdirectories =====

if(WIN32)
    # The same manifest in every program, the tests included (app/windows/panero.manifest):
    # made here, so that no target can be left out.
    configure_file(app/windows/manifest.rc.in manifest.rc @ONLY)
    execute_process(COMMAND ${CMAKE_RC_COMPILER} ${CMAKE_BINARY_DIR}/manifest.rc -O coff -o ${CMAKE_BINARY_DIR}/manifest.o
                    RESULT_VARIABLE PANERO_MANIFEST_FAILED)
    if(PANERO_MANIFEST_FAILED)
        message(FATAL_ERROR "app/windows/panero.manifest could not be compiled")
    endif()
    string(APPEND CMAKE_EXE_LINKER_FLAGS " ${CMAKE_BINARY_DIR}/manifest.o")
endif()

add_subdirectory(app)
if(PANERO_BUILD_HANDBOOK)
    add_subdirectory(doc/handbook)
endif()
if(NOT WIN32)
    # ISO images use Linux CD-ROM ioctls
    add_subdirectory(plugins/iso)
endif()
add_subdirectory(plugins/krarc)
if(BUILD_TESTING)
    add_subdirectory(autotests)
    add_subdirectory(dev/fixtures)
endif()


# ===== Translations =====

ki18n_install(po)
if(PANERO_BUILD_HANDBOOK)
    kdoctools_install(po)
endif()


# ===== Output configuration =====

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)

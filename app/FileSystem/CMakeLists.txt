set(FileSystem_SRCS
    defaultfilesystem.cpp
    dirlisterinterface.cpp
    fileitem.cpp
    filesystem.cpp
    filesystemprovider.cpp
    krpermhandler.cpp
    krquery.cpp
    krtrashhandler.cpp
    sizecalculator.cpp
    virtualfilesystem.cpp
)

# Panero: cloud/network mount helpers, shared with the Cloud library (one
# copy of their state: the revalidation hook is set by PaneroCloud)
add_library(PaneroSlowPaths STATIC paneroslowpaths.cpp paneropaths.cpp panerospecialfolders.cpp panerogiolisting.cpp)
# also in the tool plugins (through the kit's Save popup); isSlowPath() keeps no state
set_target_properties(PaneroSlowPaths PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(PaneroSlowPaths Qt5::Core Qt5::Concurrent KF5::I18n)

# Panero: finding duplicate files without the window (FM-3), unit-tested
add_library(PaneroDuplicates STATIC paneroduplicates.cpp)
target_link_libraries(PaneroDuplicates Qt5::Core)

# Panero: the facts of the metadata columns (FM-5), with KFileMetaData when found
add_library(PaneroFileFacts STATIC panerofilefacts.cpp)
target_link_libraries(PaneroFileFacts Qt5::Core)
if(KF5FileMetaData_FOUND)
    target_link_libraries(PaneroFileFacts KF5::FileMetaData)
    target_compile_definitions(PaneroFileFacts PRIVATE PANERO_HAVE_FILEMETADATA)
endif()

# Panero: the sidebar's Recent list without the window (FM-4), unit-tested
add_library(PaneroRecentList STATIC panerorecentlist.cpp)
target_link_libraries(PaneroRecentList Qt5::Core)

# Panero: Windows cloud folders (OneDrive, Google Drive, Dropbox) and their
# Cloud Files placeholders (D-020); pure parts are unit-tested on Linux
add_library(PaneroCloudFiles STATIC panerocloudfiles.cpp)
target_link_libraries(PaneroCloudFiles Qt5::Core Qt5::Gui)
if(WIN32)
    target_link_libraries(PaneroCloudFiles advapi32)
endif()

add_library(FileSystem STATIC ${FileSystem_SRCS})

target_link_libraries(FileSystem
    PaneroSlowPaths
    PaneroFileFacts
    PaneroCloudFiles
    Qt5::Concurrent
    KF5::I18n
    KF5::KIOCore
    KF5::KIOWidgets
)

if(ACL_FOUND)
    target_link_libraries(FileSystem ${ACL_LIBS})
endif(ACL_FOUND)

# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(PaneroSlowPaths)
panero_port_ready(PaneroCloudFiles)
panero_port_ready(FileSystem)

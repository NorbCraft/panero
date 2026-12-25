include(radialMap/CMakeLists.txt)
include(filelightParts/CMakeLists.txt)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/filelightParts)

# Panero: the file tree the radial map draws, and counting what takes space
# (FM-6) into it; without widgets, for the worker and its test
add_library(PaneroFileTree STATIC filelightParts/fileTree.cpp)
target_include_directories(PaneroFileTree PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/filelightParts)
target_link_libraries(PaneroFileTree Qt5::Core KF5::KIOCore)

add_library(PaneroSpace STATIC panerospace.cpp)
target_link_libraries(PaneroSpace PaneroFileTree Qt5::Core)

# the map of What Takes Space (Krusader's Disk Usage window is gone, D-069)
add_library(DiskUsage STATIC ${radialMap_SRCS} ${filelightParts_SRCS})

target_link_libraries(DiskUsage
    PaneroFileTree
    PaneroSpace
    ToolKit
    KF5::ConfigWidgets
    KF5::I18n
    KF5::IconThemes
    KF5::KIOCore
    KF5::KIOWidgets
    KF5::WidgetsAddons
)

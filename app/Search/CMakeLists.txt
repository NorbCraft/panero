set(Search_SRCS
    krsearchmod.cpp
    krsearchdialog.cpp)

add_library(Search STATIC ${Search_SRCS})

target_link_libraries(Search
    Dialogs
    KF5::I18n
    KF5::KIOCore
    KF5::WidgetsAddons
)

# Panero: the search bar's search without a window (FM-2), unit-tested
add_library(PaneroSearch STATIC panerosearch.cpp)
target_link_libraries(PaneroSearch Qt5::Core)
add_library(PaneroDesktopIndex STATIC panerodesktopindex.cpp)
target_link_libraries(PaneroDesktopIndex Qt5::Core Qt5::DBus)

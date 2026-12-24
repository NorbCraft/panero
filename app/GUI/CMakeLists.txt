set(GUI_SRCS
    dirhistorybutton.cpp
    krusaderstatus.cpp
    kfnkeys.cpp
    kcmdline.cpp
    profilemanager.cpp
    krhistorycombobox.cpp
    krremoteencodingmenu.cpp
    krtreewidget.cpp
    krstyleproxy.cpp
    krlistwidget.cpp
    mediabutton.cpp
    panerodrivefilter.cpp
    panerodialogplacement.cpp
    paneroresizeband.cpp
    panerodriveactions.cpp
    panerovolumes.cpp
    kcmdmodebutton.cpp
    recentlyclosedtabsmenu.cpp
    terminaldock.cpp)

add_library(GUI STATIC ${GUI_SRCS})

target_link_libraries(GUI
    PaneroSlowPaths
    ToolKit
    KF5::ConfigCore
    KF5::CoreAddons
    KF5::I18n
    KF5::IconThemes
    KF5::KIOCore
    KF5::KIOWidgets
    KF5::Parts
    KF5::Service
    KF5::Solid
    KF5::WidgetsAddons
)

# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(GUI)

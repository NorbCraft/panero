set(Konfigurator_SRCS
    kgcolors.cpp
    kgdependencies.cpp
    konfiguratorpage.cpp
    konfiguratoritems.cpp
    konfigurator.cpp
    kgstartup.cpp
    kgpanel.cpp
    kggeneral.cpp
    kgarchives.cpp
    kgadvanced.cpp
    kguseractions.cpp
    kgprotocols.cpp
    kgpanero.cpp
    krresulttable.cpp
    krresulttabledialog.cpp
    searchobject.cpp)

add_library(Konfigurator STATIC ${Konfigurator_SRCS})

target_link_libraries(Konfigurator
    KF5::I18n
    KF5::IconThemes
    KF5::KIOCore
    KF5::KIOWidgets
    KF5::ConfigCore
    KF5::ConfigWidgets
    KF5::WidgetsAddons
    KF5::GuiAddons
    KF5::Notifications
    KF5::Parts
    KF5::XmlGui
    Qt5::Xml
)

if(NOT WIN32)
    # Settings › Desktop Integration: Panero's Open and Save dialog for other programs (FM-8)
    target_link_libraries(Konfigurator PaneroPortalCore)
endif()

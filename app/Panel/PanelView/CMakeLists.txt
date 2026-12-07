set(PanelView_SRCS
    krinterbriefview.cpp
    krinterthumbnailview.cpp
    krinterdetailedview.cpp
    krinterview.cpp
    commandergesture.cpp
    krmousehandler.cpp
    paneroholdindicator.cpp
    krselectionmode.cpp
    krsort.cpp
    krview.cpp
    krviewfactory.cpp
    krviewitem.cpp
    krviewitemdelegate.cpp
    krviewproperties.cpp
    listmodel.cpp
)

add_library(PanelView STATIC ${PanelView_SRCS})

target_link_libraries(PanelView
    Dialogs
    GUI
    KViewer
    KF5::Archive
    KF5::ConfigCore
    KF5::CoreAddons
    KF5::I18n
    KF5::IconThemes
    KF5::KIOFileWidgets
    KF5::KIOWidgets
    KF5::Service
    KF5::WidgetsAddons
    KF5::XmlGui
)

target_link_libraries(PanelView PaneroCloudFiles ImageViewerData Qt5::Concurrent)

# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(PanelView)

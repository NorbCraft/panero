set(Dialogs_SRCS
    paneromultirenamerules.cpp
    paneromultirenamedialog.cpp
    panerosettings.cpp
    paneroquicksettings.cpp
    panerofirststart.cpp
    panerodeletequestion.cpp
    panerodestinationdialog.cpp
    panerofm11mockup.cpp
    krsqueezedtextlabel.cpp
    packgui.cpp
    packguibase.cpp
    newftpgui.cpp
    krspwidgets.cpp
    krspecialwidgets.cpp
    krpleasewait.cpp
    krmaskchoice.cpp
    krdialogs.cpp
    kurllistrequester.cpp
    popularurls.cpp
    checksumdlg.cpp
    percentalsplitter.cpp
)

add_library(Dialogs STATIC ${Dialogs_SRCS})

target_link_libraries(Dialogs
    PaneroSlowPaths
    KF5::Completion
    KF5::ConfigWidgets
    KF5::CoreAddons
    KF5::I18n
    KF5::IconThemes
    KF5::ItemViews
    KF5::KIOCore
    KF5::KIOWidgets
    KF5::Notifications
    KF5::Parts
    KF5::WidgetsAddons
)

# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(Dialogs)

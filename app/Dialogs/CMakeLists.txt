set(Dialogs_SRCS
    paneromultirenamedialog.cpp
    panerorenamebatch.cpp
    panerosettings.cpp
    paneroquicksettings.cpp
    panerofirststart.cpp
    panerodeletequestion.cpp
    panerocopypopup.cpp
    krsqueezedtextlabel.cpp
    panerocompresspopup.cpp
    paneropropertiespopup.cpp
    paneroconnectpopup.cpp
    krspwidgets.cpp
    krspecialwidgets.cpp
    krpleasewait.cpp
    krmaskchoice.cpp
    krdialogs.cpp
    kurllistrequester.cpp
    popularurls.cpp
    checksumdlg.cpp
    panerohash.cpp
    percentalsplitter.cpp
)

add_library(Dialogs STATIC ${Dialogs_SRCS})

target_link_libraries(Dialogs
    PaneroSlowPaths
    PaneroRenameRules
    ImageViewerData
    ToolKit
    Qt5::Concurrent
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

if(WIN32)
    # checksums; the sign-in to a shared folder
    target_link_libraries(Dialogs bcrypt mpr)
endif()

# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(Dialogs)

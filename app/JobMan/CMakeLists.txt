set(JobMan_SRCS
    jobman.cpp
    krjob.cpp
    panerojobwindow.cpp
    paneroactivity.cpp
    paneroactivitylooks.cpp
    paneroactivitywindow.cpp
    paneroopjournal.cpp
    paneroaskuser.cpp
    panerocloudbutton.cpp
    panerointerrupted.cpp
    paneronewfolder.cpp
    paneroadminjob.cpp
    panerorecyclejob.cpp
    paneroundo.cpp)

add_library(JobMan STATIC ${JobMan_SRCS})

target_link_libraries(JobMan
    Qt5::Concurrent
    KF5::ConfigCore
    KF5::CoreAddons
    KF5::I18n
    KF5::KIOWidgets
    KF5::Notifications
    KF5::WidgetsAddons
    PaneroToolIdentity
    ToolKitData
)
# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(JobMan)

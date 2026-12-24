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
    panerorecyclebin.cpp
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
)
if(WIN32)
    # Recycle Bin: current user's SID (advapi32), SHChangeNotify (shell32)
    target_link_libraries(JobMan advapi32 shell32)
endif()

# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(JobMan)

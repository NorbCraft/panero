# Panero PDF (Phase 26, TOOLS-SPEC §2): a tool plugin on the tool kit, with Poppler-Qt5.
# Built when Poppler-Qt5 is found (as Quick View's PDF pages); loaded on the first PDF.

# The document and its views: no plugin code, so the tests can link it
add_library(PdfToolData STATIC paneropdfdocument.cpp paneropdfappearance.cpp paneropdffill.cpp paneropdfprintjob.cpp paneropdfpageedit.cpp paneropdfphotopage.cpp paneropdfpreview.cpp)
set_target_properties(PdfToolData PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(PdfToolData PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PdfToolData PUBLIC Qt5::Gui PRIVATE Poppler::Qt5 KF5::I18n)
# Poppler's form header (poppler-form.h, Poppler 23.06 on) needs C++17: only
# the one file that includes Poppler is built so; its code stays C++11 style.
set_source_files_properties(paneropdfdocument.cpp PROPERTIES COMPILE_OPTIONS -std=gnu++17)

add_library(panero_pdf MODULE
    paneropdftool.cpp
    paneropdfwindow.cpp
    paneropdfview.cpp
    paneropdfpages.cpp
    paneropdfprintmode.cpp
    paneropdfsend.cpp
    paneropdfsigned.cpp
    paneropdfpagesmode.cpp
    paneropdffillmode.cpp
    paneropdfnewfiles.cpp
    paneropdfcombine.cpp
)
target_link_libraries(panero_pdf
    PdfToolData
    ToolKit
    PaneroToolIdentity
    PaneroPopups
    Qt5::Widgets
    Qt5::Concurrent
    Qt5::PrintSupport
    KF5::ConfigCore
    KF5::CoreAddons
    KF5::I18n
    KF5::KIOCore
    KF5::WidgetsAddons
)
if(WIN32)
    # no CUPS there: the pages are drawn for the printer
    target_sources(panero_pdf PRIVATE paneropdfwinprint.cpp)
    target_link_libraries(panero_pdf PaneroWinPrinter)
endif()
set_target_properties(panero_pdf PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/tools)
install(TARGETS panero_pdf DESTINATION ${PANERO_PRIVATE_PLUGIN_DIR}/tools)

if(BUILD_TESTING)
    include(ECMAddTests)
    find_package(Qt5Test REQUIRED)
    ecm_add_test(../../autotests/paneropdfprintjobtest.cpp
        LINK_LIBRARIES Qt5::Test PdfToolData KF5::I18n)
    ecm_add_test(../../autotests/paneropdfpageedittest.cpp
        LINK_LIBRARIES Qt5::Test PdfToolData)
    ecm_add_test(../../autotests/paneropdfphotopagetest.cpp
        LINK_LIBRARIES Qt5::Test PdfToolData KF5::I18n)
    ecm_add_test(../../autotests/paneropdfpreviewtest.cpp
        LINK_LIBRARIES Qt5::Test PdfToolData)
    ecm_add_test(../../autotests/paneropdffilltest.cpp
        LINK_LIBRARIES Qt5::Test PdfToolData KF5::I18n)
    if(WIN32)
        ecm_add_test(../../autotests/panerowinprintertest.cpp paneropdfwinprint.cpp
            TEST_NAME panerowinprintertest
            LINK_LIBRARIES Qt5::Test Qt5::PrintSupport PdfToolData PaneroWinPrinter KF5::I18n)
    endif()
endif()

# port-ready code (D-056); paneropdfdocument.cpp includes Poppler (an exception)
panero_port_ready(PdfToolData)
panero_port_ready(panero_pdf)

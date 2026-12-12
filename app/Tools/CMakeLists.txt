# Tools as plugins and the tool service (D-055, dev/ARCHITECTURE.md section 7)

# the window identity of a tool; static, linked into the program and into each plugin
add_library(PaneroToolIdentity STATIC panerotoolidentity.cpp)
set_target_properties(PaneroToolIdentity PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(PaneroToolIdentity Qt5::Widgets)
if(NOT WIN32)
    find_package(XCB QUIET COMPONENTS XCB)
    if(TARGET XCB::XCB)
        target_link_libraries(PaneroToolIdentity XCB::XCB)
        target_compile_definitions(PaneroToolIdentity PRIVATE PANERO_HAVE_TOOL_XCB)
    endif()
endif()

add_library(Tools STATIC panerotools.cpp)
target_link_libraries(Tools Qt5::Widgets Qt5::DBus KF5::I18n KF5::WindowSystem PaneroToolIdentity)

# The development test tool: built with the tests, never packaged. Window tests install
# it into the stage with -DPANERO_INSTALL_TEST_TOOL=ON.
option(PANERO_INSTALL_TEST_TOOL "Install the development test tool plugin (window tests only)" OFF)
if(BUILD_TESTING OR PANERO_INSTALL_TEST_TOOL)
    add_library(panero_test MODULE testtool/panerotesttool.cpp)
    target_link_libraries(panero_test Qt5::Widgets PaneroToolIdentity)
    set_target_properties(panero_test PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/tools)
    if(PANERO_INSTALL_TEST_TOOL)
        install(TARGETS panero_test DESTINATION ${PANERO_PRIVATE_PLUGIN_DIR}/tools)
    endif()
    panero_port_ready(panero_test)
endif()

# The tools' menu entries and icons, hidden until each tool exists (NoDisplay)
foreach(tool pdf player text)
    set(_entry io.github.norbcraft.panero.${tool}.desktop)
    if(tool STREQUAL "pdf" AND PANERO_HAVE_POPPLER)
        # Panero PDF is built (Phase 26): shown in the menu, offered for PDFs in Open With
        file(READ ${_entry} _text)
        string(REGEX REPLACE "# Hidden until[^\n]*\n" "" _text "${_text}")
        string(REPLACE "NoDisplay=true\n" "MimeType=application/pdf;\nKeywords=pdf;document;reader;viewer;print;pages;\n" _text "${_text}")
        file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/${_entry} "${_text}")
        set(_entry ${CMAKE_CURRENT_BINARY_DIR}/${_entry})
    endif()
    install(FILES ${_entry} DESTINATION ${KDE_INSTALL_APPDIR})
    install(FILES ../icons/panero/panero-${tool}.svg DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps
        RENAME io.github.norbcraft.panero.${tool}.svg)
endforeach()

# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(PaneroToolIdentity)
panero_port_ready(Tools)

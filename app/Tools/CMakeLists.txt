# Tools as plugins and the tool service (D-055, dev/ARCHITECTURE.md section 7)

# the window identity of a tool; static, linked into the program and into each plugin
# and how an open window comes to the front (Wayland's activation tokens)
add_library(PaneroToolIdentity STATIC panerotoolidentity.cpp panerowindowfront.cpp)
set_target_properties(PaneroToolIdentity PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(PaneroToolIdentity Qt5::Widgets KF5::WindowSystem)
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
    if(tool STREQUAL "player" AND PANERO_HAVE_PLAYER)
        # Panero Player is built (Phase 27): shown in the menu, offered for videos and music in Open With
        set(_types "video/mp4;video/x-matroska;video/webm;video/x-msvideo;video/quicktime;video/mpeg;video/ogg;video/x-flv;video/x-ms-wmv;video/3gpp;video/mp2t;video/x-m4v;")
        string(APPEND _types "audio/mpeg;audio/mp4;audio/x-m4a;audio/aac;audio/flac;audio/x-flac;audio/ogg;audio/x-vorbis+ogg;audio/x-opus+ogg;audio/opus;audio/x-wav;audio/wav;audio/x-ms-wma;audio/x-aiff;audio/x-ape;audio/x-matroska;audio/x-wavpack;")
        file(READ ${_entry} _text)
        string(REGEX REPLACE "# Hidden until[^\n]*\n" "" _text "${_text}")
        string(REPLACE "NoDisplay=true\n" "MimeType=${_types}\nKeywords=video;audio;music;movie;player;subtitles;\n" _text "${_text}")
        file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/${_entry} "${_text}")
        set(_entry ${CMAKE_CURRENT_BINARY_DIR}/${_entry})
    endif()
    if(tool STREQUAL "text" AND PANERO_HAVE_TEXT)
        # Panero Text is built (Phase 31): shown in the menu, offered for text files in Open With
        set(_types "text/plain;text/markdown;text/x-markdown;text/x-log;text/csv;text/tab-separated-values;text/x-readme;")
        string(APPEND _types "text/x-csrc;text/x-chdr;text/x-c++src;text/x-c++hdr;text/x-python;text/x-python3;text/x-java;text/x-go;text/rust;text/x-cmake;text/x-makefile;")
        string(APPEND _types "text/css;text/javascript;application/javascript;application/json;application/xml;text/xml;application/x-yaml;application/toml;")
        string(APPEND _types "application/x-shellscript;text/x-script.python;text/x-patch;text/x-diff;text/x-tex;application/x-perl;text/x-sql;")
        file(READ ${_entry} _text)
        string(REGEX REPLACE "# Hidden until[^\n]*\n" "" _text "${_text}")
        string(REPLACE "NoDisplay=true\n" "MimeType=${_types}\nKeywords=text;editor;markdown;notes;code;configuration;\n" _text "${_text}")
        file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/${_entry} "${_text}")
        set(_entry ${CMAKE_CURRENT_BINARY_DIR}/${_entry})
    endif()
    install(FILES ${_entry} DESTINATION ${KDE_INSTALL_APPDIR})
    install(FILES ../icons/panero/panero-${tool}.svg DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps
        RENAME io.github.norbcraft.panero.${tool}.svg)
    # raster sizes too, as for Panero's icon (dev/scripts/render-icons.sh): taskbars pick a fixed size
    foreach(size 16 22 24 32 48 64 128 256)
        install(FILES ../icons/panero/${size}-apps-io.github.norbcraft.panero.${tool}.png
            DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/${size}x${size}/apps
            RENAME io.github.norbcraft.panero.${tool}.png)
    endforeach()
endforeach()

# port-ready code (D-056): Panero's own files build without removed Qt 5/KF5 API
panero_port_ready(PaneroToolIdentity)
panero_port_ready(Tools)

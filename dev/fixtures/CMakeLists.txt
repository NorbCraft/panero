# Test fixture generators (Phase 25A): built with the tests, never installed.
add_executable(panero-fixture-pdf panerofixturepdf.cpp)
target_link_libraries(panero-fixture-pdf Qt5::Gui)
set_target_properties(panero-fixture-pdf PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

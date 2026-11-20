# SPDX-License-Identifier: GPL-2.0-or-later
# Panero autotests (upstream Krusader 2.8.1 has none; see dev/DECISIONS.md D-005).
include(ECMAddTests)
find_package(Qt5 ${MIN_QT_VERSION} CONFIG REQUIRED Test)

ecm_add_test(paneroimporttest.cpp ../app/paneroimport.cpp
    TEST_NAME paneroimporttest
    LINK_LIBRARIES Qt5::Test KF5::ConfigCore KF5::I18n KF5::WidgetsAddons)
target_include_directories(paneroimporttest PRIVATE ${CMAKE_SOURCE_DIR}/app)

ecm_add_test(commandergesturetest.cpp ../app/Panel/PanelView/commandergesture.cpp
    TEST_NAME commandergesturetest
    LINK_LIBRARIES Qt5::Test Qt5::Core)
target_include_directories(commandergesturetest PRIVATE ${CMAKE_SOURCE_DIR}/app/Panel/PanelView)

ecm_add_test(panerothemetest.cpp ../app/Panel/panerotheme.cpp
    TEST_NAME panerothemetest
    LINK_LIBRARIES Qt5::Test Qt5::Widgets KF5::ConfigCore)
target_include_directories(panerothemetest PRIVATE ${CMAKE_SOURCE_DIR}/app/Panel ${CMAKE_SOURCE_DIR}/app)

ecm_add_test(paneropathstest.cpp ../app/Panel/paneropaths.cpp
    TEST_NAME paneropathstest
    LINK_LIBRARIES Qt5::Test Qt5::Core)
target_include_directories(paneropathstest PRIVATE ${CMAKE_SOURCE_DIR}/app/Panel)

# Existing server settings remain compatible after the cloud change.
ecm_add_test(panerocloudtest.cpp
    TEST_NAME panerocloudtest
    LINK_LIBRARIES Qt5::Test Cloud)
target_include_directories(panerocloudtest PRIVATE ${CMAKE_SOURCE_DIR}/app/Cloud)

if(TARGET kio_panerocloud)
    ecm_add_test(panerosystemcloudtest.cpp
        TEST_NAME panerosystemcloudtest
        LINK_LIBRARIES Qt5::Test KF5::KIOCore PaneroSystemCloud)
    target_include_directories(panerosystemcloudtest PRIVATE ${CMAKE_SOURCE_DIR}/app/Cloud)
    target_compile_definitions(panerosystemcloudtest PRIVATE PANERO_TEST_PLUGIN_DIR="${CMAKE_BINARY_DIR}/plugins")
    add_dependencies(panerosystemcloudtest kio_panerocloud)
endif()

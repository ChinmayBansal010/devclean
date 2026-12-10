cmake_minimum_required(VERSION 3.20)

project(devclean VERSION 1.2.0 LANGUAGES CXX)

set(DEVCLEAN_PROJECT_DESCRIPTION "Developer environment intelligence and cleanup platform")

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DEVCLEAN_ENABLE_SANITIZERS "Build with AddressSanitizer and UBSan" OFF)
option(ENABLE_SANITIZERS "Compatibility alias for sanitizer builds" OFF)
option(DEVCLEAN_BUILD_GUI "Build the optional Qt 6 desktop dashboard" OFF)

include(GNUInstallDirs)
include(CTest)
include(cmake/DevCleanWarnings.cmake)
include(cmake/DevCleanSanitizers.cmake)
include_directories(include)

enable_testing()

find_package(nlohmann_json CONFIG REQUIRED)

file(GLOB DEVCLEAN_ENGINE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/*.cpp")

add_library(devclean_core
    src/core/Application.cpp
    src/core/CacheInsights.cpp
    src/core/StorageBudget.cpp
    src/core/CleanupPlanner.cpp
    src/core/CleanupPolicy.cpp
    src/core/ArgumentParser.cpp
    src/core/CommandDispatcher.cpp
    src/core/Config.cpp
    src/core/DeveloperProfiles.cpp
    src/core/PolicyEngine.cpp
    src/core/ScanHistory.cpp
    ${DEVCLEAN_ENGINE_SOURCES}

    src/commands/AnalyzeCommand.cpp
    src/commands/DashboardCommand.cpp
    src/commands/ScanCommand.cpp
    src/commands/CleanCommand.cpp
    src/commands/DoctorCommand.cpp
    src/commands/DuplicatesCommand.cpp
    src/commands/HistoryCommand.cpp
    src/commands/RecommendCommand.cpp
    src/commands/RestoreCommand.cpp
    src/commands/StatsCommand.cpp
    src/commands/VersionCommand.cpp
    src/commands/ProfileCommand.cpp
    src/commands/PluginCommand.cpp
    src/commands/CiCommand.cpp

    src/scanner/ScannerEngine.cpp
    src/scanner/ScanMetadata.cpp
    src/scanner/CacheRegistry.cpp
    src/scanner/PluginLoader.cpp

    src/platform/Filesystem.cpp
    src/platform/ToolDetector.cpp

    src/cleaner/CleanEngine.cpp

    src/utils/Formatter.cpp
    src/utils/StringUtils.cpp
    src/utils/ThreadPool.cpp
    src/utils/TerminalUtils.cpp
)

target_compile_definitions(devclean_core PRIVATE DEVCLEAN_VERSION="${PROJECT_VERSION}")
if(WIN32)
    target_compile_definitions(devclean_core PRIVATE NOMINMAX)
endif()
target_link_libraries(devclean_core PRIVATE nlohmann_json::nlohmann_json)

add_executable(devclean src/main.cpp)
add_executable(devclean_tests tests/cli_tests.cpp)
add_executable(devclean_parser_tests tests/unit/argument_parser_tests.cpp)
add_executable(devclean_formatter_tests tests/unit/formatter_tests.cpp)
add_executable(devclean_config_tests tests/unit/config_tests.cpp)
add_executable(devclean_scanner_tests tests/unit/scanner_tests.cpp)
add_executable(devclean_scan_result_tests tests/unit/scan_result_tests.cpp)
add_executable(devclean_cache_insights_tests tests/unit/cache_insights_tests.cpp)
add_executable(devclean_doctor_tests tests/unit/doctor_tests.cpp)

set(DEVCLEAN_FOCUSED_TEST_TARGETS)
file(GLOB DEVCLEAN_FOCUSED_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/focused/*.cpp")
foreach(test_source ${DEVCLEAN_FOCUSED_TEST_SOURCES})
    get_filename_component(test_name ${test_source} NAME_WE)
    set(test_target "devclean_${test_name}")
    add_executable(${test_target} ${test_source})
    target_link_libraries(${test_target} PRIVATE devclean_core)
    devclean_enable_warnings(${test_target})
    add_test(NAME "devclean.focused.${test_name}" COMMAND ${test_target})
    list(APPEND DEVCLEAN_FOCUSED_TEST_TARGETS ${test_target})
endforeach()

add_executable(devclean_benchmark src/benchmark.cpp)

if(DEVCLEAN_BUILD_GUI)
    set(CMAKE_AUTOMOC ON)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)
    add_executable(devclean_gui
        src/gui/main.cpp
        src/gui/DashboardWindow.cpp
        src/gui/GuiFormat.cpp
        src/gui/GrowthChart.cpp
        src/gui/GuiPreferences.cpp
        src/gui/ScanTaskController.cpp
        src/gui/pages/CleanupPage.cpp
        src/gui/pages/HistoryPage.cpp
        src/gui/pages/PoliciesPage.cpp
        src/gui/pages/PluginsPage.cpp
        src/gui/pages/SettingsPage.cpp
        src/gui/pages/AboutPage.cpp
        src/gui/pages/StorageExplorerPage.cpp
        src/gui/pages/DuplicatesPage.cpp
    )
    target_link_libraries(devclean_gui PRIVATE devclean_core Qt6::Widgets)
    target_include_directories(devclean_gui PRIVATE src)
    devclean_enable_warnings(devclean_gui)
    install(TARGETS devclean_gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

    add_executable(devclean_gui_smoke_tests
        tests/gui/gui_smoke.cpp
        src/gui/DashboardWindow.cpp
        src/gui/GuiFormat.cpp
        src/gui/GrowthChart.cpp
        src/gui/GuiPreferences.cpp
        src/gui/ScanTaskController.cpp
        src/gui/pages/CleanupPage.cpp
        src/gui/pages/HistoryPage.cpp
        src/gui/pages/PoliciesPage.cpp
        src/gui/pages/PluginsPage.cpp
        src/gui/pages/SettingsPage.cpp
        src/gui/pages/AboutPage.cpp
        src/gui/pages/StorageExplorerPage.cpp
        src/gui/pages/DuplicatesPage.cpp
    )
    target_link_libraries(devclean_gui_smoke_tests PRIVATE devclean_core Qt6::Widgets)
    target_include_directories(devclean_gui_smoke_tests PRIVATE src)
    devclean_enable_warnings(devclean_gui_smoke_tests)
    add_test(NAME devclean.gui.smoke COMMAND devclean_gui_smoke_tests)
    set_tests_properties(devclean.gui.smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

foreach(target
    devclean
    devclean_tests
    devclean_parser_tests
    devclean_formatter_tests
    devclean_config_tests
    devclean_scanner_tests
    devclean_scan_result_tests
    devclean_cache_insights_tests
    devclean_doctor_tests
    devclean_benchmark)
    target_link_libraries(${target} PRIVATE devclean_core)
    devclean_enable_warnings(${target})
endforeach()

devclean_enable_warnings(devclean_core)

add_test(NAME devclean.integration.cli COMMAND devclean_tests)
add_test(NAME devclean.unit.argument_parser COMMAND devclean_parser_tests)
add_test(NAME devclean.unit.formatter COMMAND devclean_formatter_tests)
add_test(NAME devclean.unit.config COMMAND devclean_config_tests)
add_test(NAME devclean.integration.scanner COMMAND devclean_scanner_tests)
add_test(NAME devclean.unit.scan_result COMMAND devclean_scan_result_tests)
add_test(NAME devclean.unit.cache_insights COMMAND devclean_cache_insights_tests)
add_test(NAME devclean.unit.doctor COMMAND devclean_doctor_tests)

install(TARGETS devclean devclean_benchmark RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES docs/devclean.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
install(FILES scripts/devclean-completion.bash DESTINATION ${CMAKE_INSTALL_DATADIR}/bash-completion/completions RENAME devclean)
install(FILES completions/devclean.fish DESTINATION ${CMAKE_INSTALL_DATADIR}/fish/vendor_completions.d)
install(FILES completions/devclean.zsh DESTINATION ${CMAKE_INSTALL_DATADIR}/zsh/site-functions RENAME _devclean)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/devclean)
install(FILES docs/config.example.json docs/plugin-schema.json DESTINATION ${CMAKE_INSTALL_DATADIR}/devclean)

set(CPACK_PACKAGE_NAME "devclean")
set(CPACK_PACKAGE_VENDOR "devclean")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Developer cache cleaner")
set(CPACK_PACKAGE_DESCRIPTION ${DEVCLEAN_PROJECT_DESCRIPTION})
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_CONTACT "devclean@example.com")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "devclean@example.com")
set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_RPM_PACKAGE_LICENSE "MIT")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "DevClean")
set(CPACK_STRIP_FILES TRUE)
set(CPACK_SOURCE_IGNORE_FILES "/build/;/build-.*/;/.git/;/vcpkg/installed/;/vcpkg/packages/")

if(WIN32)
    set(CPACK_GENERATOR "ZIP")
elseif(APPLE)
    set(CPACK_GENERATOR "TGZ;ZIP")
else()
    set(CPACK_GENERATOR "TGZ;DEB;RPM;ZIP")
endif()

include(CPack)

configure_file(cmake/cmake_uninstall.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake @ONLY)
add_custom_target(uninstall
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake
    COMMENT "Removing installed DevClean files")

if(DEVCLEAN_ENABLE_SANITIZERS OR ENABLE_SANITIZERS)
    devclean_enable_sanitizers(devclean_core)
    foreach(target
        devclean
        devclean_tests
        devclean_parser_tests
        devclean_formatter_tests
        devclean_config_tests
        devclean_scanner_tests
        devclean_scan_result_tests
        devclean_cache_insights_tests
        devclean_doctor_tests
        devclean_benchmark
        ${DEVCLEAN_FOCUSED_TEST_TARGETS})
        devclean_enable_sanitizers(${target})
    endforeach()
    if(DEVCLEAN_BUILD_GUI)
        devclean_enable_sanitizers(devclean_gui)
        devclean_enable_sanitizers(devclean_gui_smoke_tests)
    endif()
endif()

find_program(CLANG_FORMAT_EXECUTABLE NAMES clang-format)
if(CLANG_FORMAT_EXECUTABLE)
    add_custom_target(format
        COMMAND ${CLANG_FORMAT_EXECUTABLE} -i src/*.cpp src/*/*.cpp include/*.hpp include/*/*.hpp tests/*.cpp tests/unit/*.cpp tests/focused/*.cpp
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()

find_program(CLANG_TIDY_EXECUTABLE NAMES clang-tidy)
if(CLANG_TIDY_EXECUTABLE)
    add_custom_target(tidy
        COMMAND ${CLANG_TIDY_EXECUTABLE} -p ${CMAKE_BINARY_DIR} src/main.cpp src/core/*.cpp src/commands/*.cpp src/scanner/*.cpp src/platform/*.cpp src/cleaner/*.cpp src/utils/*.cpp src/engine/*.cpp tests/cli_tests.cpp tests/unit/*.cpp tests/focused/*.cpp
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()

find_program(CPPCHECK_EXECUTABLE NAMES cppcheck)
if(CPPCHECK_EXECUTABLE)
    add_custom_target(cppcheck
        COMMAND ${CPPCHECK_EXECUTABLE} --enable=warning,performance,portability --std=c++23 include src tests
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()

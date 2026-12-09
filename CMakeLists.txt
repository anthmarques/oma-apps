cmake_minimum_required(VERSION 3.21)
project(oma-apps VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(OMA_APPS_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

find_package(Qt6 REQUIRED COMPONENTS Concurrent Core Gui Network Qml Quick QuickControls2 Test)

# Shared strict warning flags applied PRIVATE to all project targets so
# third-party headers remain unaffected while project code stays warning-free.
add_library(oma_warnings INTERFACE)
target_compile_options(oma_warnings INTERFACE -Wall -Wextra -Wpedantic)
if(OMA_APPS_WARNINGS_AS_ERRORS)
  target_compile_options(oma_warnings INTERFACE -Werror)
endif()

# ---------------------------------------------------------------------------
# Architectural Layer Libraries (see docs/adr/0001 and docs/adr/0002)
# Dependencies are strictly unidirectional so SRP boundaries are enforced at
# compile time.
# ---------------------------------------------------------------------------

# 1. Domain layer: pure value objects and rules (Qt6::Core only).
add_library(oma_domain INTERFACE)
target_include_directories(oma_domain INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(oma_domain INTERFACE Qt6::Core)

# 2. Infrastructure layer: testable OS ports and adapters.
add_library(oma_infra STATIC
  src/infra/i_process_runner.h
  src/infra/qt_process_runner.h
  src/infra/qt_process_runner.cpp
  src/infra/i_filesystem_watcher.h
  src/infra/package_system_watcher.h
  src/infra/package_system_watcher.cpp
  src/infra/i_privilege_runner.h
  src/infra/pkexec_privilege_runner.h
  src/infra/pkexec_privilege_runner.cpp
  src/infra/i_terminal_launcher.h
  src/infra/omarchy_terminal_launcher.h
  src/infra/omarchy_terminal_launcher.cpp
  src/infra/i_app_launcher.h
  src/infra/desktop_app_launcher.h
  src/infra/desktop_app_launcher.cpp
)
target_include_directories(oma_infra PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(oma_infra
  PUBLIC oma_domain Qt6::Core
  PRIVATE oma_warnings
)

# 3. Services layer: focused read/write domain use cases and parsers.
add_library(oma_services STATIC
  src/services/desktop_entry_parser.h
  src/services/desktop_entry_parser.cpp
  src/services/package_catalog_service.h
  src/services/package_catalog_service.cpp
  src/services/application_discovery_service.h
  src/services/application_discovery_service.cpp
  src/services/update_check_service.h
  src/services/update_check_service.cpp
  src/services/removal_analyzer_service.h
  src/services/removal_analyzer_service.cpp
  src/services/package_mutation_service.h
  src/services/package_mutation_service.cpp
  src/services/webapp_mutation_service.h
  src/services/webapp_mutation_service.cpp
)
target_include_directories(oma_services PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(oma_services
  PUBLIC oma_domain oma_infra
  PRIVATE oma_warnings
)

# 4. Omarchy integration layer: live theme, Hyprland rounding, and i18n.
add_library(oma_omarchy STATIC
  src/omarchy/theme.h
  src/omarchy/theme.cpp
  src/omarchy/translator.h
  src/omarchy/translator.cpp
)
target_include_directories(oma_omarchy PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(oma_omarchy
  PUBLIC Qt6::Core Qt6::Gui Qt6::Network
  PRIVATE oma_warnings
)

# 5. Presentation models & controller layer: Qt bindings and UI facade.
add_library(oma_models STATIC
  src/models/format_utils.h
  src/models/application_list_model.h
  src/models/application_list_model.cpp
  src/models/application_filter_model.h
  src/models/application_filter_model.cpp
  src/models/package_list_model.h
  src/models/package_list_model.cpp
  src/models/package_filter_model.h
  src/models/package_filter_model.cpp
  src/controllers/app_controller.h
  src/controllers/app_controller.cpp
)
target_include_directories(oma_models PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(oma_models
  PUBLIC oma_domain oma_services Qt6::Core Qt6::Concurrent
  PRIVATE oma_warnings
)

# 6. Headless CLI layer: subcommands and JSON serialization (no GUI deps).
add_library(oma_cli STATIC
  src/cli/cli_parser.h
  src/cli/cli_parser.cpp
  src/cli/json_serializer.h
  src/cli/json_serializer.cpp
  src/cli/cli_runner.h
  src/cli/cli_runner.cpp
)
target_include_directories(oma_cli PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(oma_cli
  PUBLIC oma_domain oma_services
  PRIVATE oma_warnings
)

# ---------------------------------------------------------------------------
# Application Executable
# ---------------------------------------------------------------------------
add_executable(oma-apps
  src/main.cpp
  src/resources.qrc
)
target_compile_definitions(oma-apps PRIVATE OMA_APPS_VERSION="${PROJECT_VERSION}")
target_link_libraries(oma-apps
  PRIVATE
    oma_models
    oma_omarchy
    oma_cli
    oma_warnings
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)

# ---------------------------------------------------------------------------
# Tests (all executed offscreen via `bin/test`)
# ---------------------------------------------------------------------------
enable_testing()

function(oma_add_test target_name source_file)
  cmake_parse_arguments(ARG "WITH_RESOURCES" "" "LIBS" ${ARGN})
  set(test_sources ${source_file})
  if(ARG_WITH_RESOURCES)
    list(APPEND test_sources src/resources.qrc)
  endif()
  add_executable(${target_name} ${test_sources})
  target_include_directories(${target_name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  target_link_libraries(${target_name} PRIVATE ${ARG_LIBS} oma_warnings Qt6::Test)
  add_test(NAME ${target_name} COMMAND ${target_name})
  set_tests_properties(${target_name} PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endfunction()

oma_add_test(test_desktop_parser tests/test_desktop_parser.cpp
  LIBS oma_services
)

oma_add_test(test_package_catalog tests/test_package_catalog.cpp
  LIBS oma_services
)

oma_add_test(test_app_discovery tests/test_app_discovery.cpp
  LIBS oma_services
)

oma_add_test(test_update_check tests/test_update_check.cpp
  LIBS oma_services
)

oma_add_test(test_system_watcher tests/test_system_watcher.cpp
  LIBS oma_infra
)

oma_add_test(test_removal_analyzer tests/test_removal_analyzer.cpp
  LIBS oma_services
)

oma_add_test(test_package_mutation tests/test_package_mutation.cpp
  LIBS oma_services
)

oma_add_test(test_webapp_mutation tests/test_webapp_mutation.cpp
  LIBS oma_services
)

oma_add_test(test_cli tests/test_cli.cpp
  LIBS oma_cli oma_services
)
target_compile_definitions(test_cli PRIVATE OMA_APPS_BINARY="$<TARGET_FILE:oma-apps>")
add_dependencies(test_cli oma-apps)

oma_add_test(test_models tests/test_models.cpp
  LIBS oma_models
)

oma_add_test(test_controller tests/test_controller.cpp
  LIBS oma_models
)

oma_add_test(test_theme_translator tests/test_theme_translator.cpp
  LIBS oma_omarchy
)

oma_add_test(test_catalogs tests/test_catalogs.cpp
  LIBS oma_omarchy
)

oma_add_test(test_ui tests/test_ui.cpp
  WITH_RESOURCES
  LIBS oma_models oma_omarchy Qt6::Qml Qt6::Quick Qt6::QuickControls2
)

# ---------------------------------------------------------------------------
# Install Rules
# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
# ---------------------------------------------------------------------------
include(GNUInstallDirs)
install(TARGETS oma-apps RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/oma-apps.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/oma-apps.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/oma-apps)

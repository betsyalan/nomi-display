cmake_minimum_required(VERSION 3.20)
project(nomi_host_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
enable_testing()
find_package(Threads REQUIRED)

function(nomi_add_host_test name)
  add_executable(${name} ${ARGN})
  target_include_directories(${name} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_common/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_config/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_config/private_include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/cjson
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_storage/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_storage/private_include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/app_sdk/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/app_sdk/private_include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../main/app_shell/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_ui/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_ui/private_include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_time/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_time/private_include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_net/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_net/private_include)
  target_compile_options(${name} PRIVATE -Wall -Wextra -Werror -UNDEBUG)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

nomi_add_host_test(test_core_common test_core_common.c)
nomi_add_host_test(test_core_config_schema
  test_core_config_schema.c
  ../../components/core_config/src/config_schema.c)
nomi_add_host_test(test_core_config_value
  test_core_config_value.c
  ../../components/core_config/src/config_value.c)
nomi_add_host_test(test_core_storage_managed
  test_core_storage_managed.c
  fake_storage_backend.c
  ../../components/core_storage/src/storage_managed_file.c)
nomi_add_host_test(test_core_storage_path
  test_core_storage_path.c
  ../../components/core_storage/src/storage_path.c)
nomi_add_host_test(test_core_storage_app
  test_core_storage_app.c
  fake_storage_backend.c
  ../../components/core_storage/src/storage_managed_file.c
  ../../components/core_storage/src/storage_path.c
  ../../components/core_storage/src/storage_app_api.c)
nomi_add_host_test(test_core_storage_nvs
  test_core_storage_nvs.c
  fake_nvs_backend.c
  ../../components/core_storage/src/storage_nvs.c)
nomi_add_host_test(test_core_storage_config_file
  test_core_storage_config_file.c
  fake_storage_backend.c
  ../../components/core_storage/src/storage_managed_file.c
  ../../components/core_storage/src/storage_path.c
  ../../components/core_storage/src/storage_app_api.c)
nomi_add_host_test(test_core_storage_target_dir_stats
  test_core_storage_target_dir_stats.c)
nomi_add_host_test(test_core_config_json
  test_core_config_json.c
  ../../components/core_config/src/config_json.c
  ../../components/cjson/cJSON.c)
set_source_files_properties(../../components/cjson/cJSON.c PROPERTIES
  COMPILE_OPTIONS "-Wno-deprecated-declarations")
nomi_add_host_test(test_core_config_engine
  test_core_config_engine.c
  fake_nvs_backend.c
  fake_storage_backend.c
  ../../components/core_config/src/config_schema.c
  ../../components/core_config/src/config_value.c
  ../../components/core_config/src/config_core_schema.c
  ../../components/core_config/src/config_engine.c
  ../../components/core_config/src/config_json.c
  ../../components/cjson/cJSON.c
  ../../components/core_storage/src/storage_nvs.c
  ../../components/core_storage/src/storage_managed_file.c
  ../../components/core_storage/src/storage_path.c
  ../../components/core_storage/src/storage_app_api.c)
nomi_add_host_test(test_app_sdk
  test_app_sdk.c
  fake_nvs_backend.c
  fake_storage_backend.c
  fake_ui_port.c
  ../../components/app_sdk/src/app_sdk.c
  ../../components/core_ui/src/ui_scope.c
  ../../components/core_config/src/config_schema.c
  ../../components/core_config/src/config_value.c
  ../../components/core_config/src/config_core_schema.c
  ../../components/core_config/src/config_engine.c
  ../../components/core_config/src/config_json.c
  ../../components/cjson/cJSON.c
  ../../components/core_storage/src/storage_nvs.c
  ../../components/core_storage/src/storage_managed_file.c
  ../../components/core_storage/src/storage_path.c
  ../../components/core_storage/src/storage_app_api.c)
target_link_libraries(test_app_sdk PRIVATE Threads::Threads)
nomi_add_host_test(test_core_config_apps_state
  test_core_config_apps_state.c
  fake_nvs_backend.c
  fake_storage_backend.c
  ../../components/core_config/src/config_schema.c
  ../../components/core_config/src/config_value.c
  ../../components/core_config/src/config_core_schema.c
  ../../components/core_config/src/config_engine.c
  ../../components/core_config/src/config_json.c
  ../../components/core_config/src/config_apps_state.c
  ../../components/cjson/cJSON.c
  ../../components/core_storage/src/storage_nvs.c
  ../../components/core_storage/src/storage_managed_file.c
  ../../components/core_storage/src/storage_path.c
  ../../components/core_storage/src/storage_app_api.c)
nomi_add_host_test(test_app_shell_registry
  test_app_shell_registry.c
  ../../main/app_shell/src/app_registry.c
  ../../components/core_config/src/config_schema.c)
nomi_add_host_test(test_app_shell_lifecycle
  test_app_shell_lifecycle.c
  fake_nvs_backend.c
  fake_storage_backend.c
  fake_ui_port.c
  ../../main/app_shell/src/app_shell.c
  ../../main/app_shell/src/app_registry.c
  ../../components/app_sdk/src/app_sdk.c
  ../../components/core_ui/src/ui_scope.c
  ../../components/core_config/src/config_schema.c
  ../../components/core_config/src/config_value.c
  ../../components/core_config/src/config_core_schema.c
  ../../components/core_config/src/config_engine.c
  ../../components/core_config/src/config_json.c
  ../../components/core_config/src/config_apps_state.c
  ../../components/cjson/cJSON.c
  ../../components/core_storage/src/storage_nvs.c
  ../../components/core_storage/src/storage_managed_file.c
  ../../components/core_storage/src/storage_path.c
  ../../components/core_storage/src/storage_app_api.c)
target_link_libraries(test_app_shell_lifecycle PRIVATE Threads::Threads)
nomi_add_host_test(test_app_shell_state
  test_app_shell_state.c
  fake_nvs_backend.c
  fake_storage_backend.c
  fake_ui_port.c
  ../../main/app_shell/src/app_shell.c
  ../../main/app_shell/src/app_registry.c
  ../../components/app_sdk/src/app_sdk.c
  ../../components/core_ui/src/ui_scope.c
  ../../components/core_config/src/config_schema.c
  ../../components/core_config/src/config_value.c
  ../../components/core_config/src/config_core_schema.c
  ../../components/core_config/src/config_engine.c
  ../../components/core_config/src/config_json.c
  ../../components/core_config/src/config_apps_state.c
  ../../components/cjson/cJSON.c
  ../../components/core_storage/src/storage_nvs.c
  ../../components/core_storage/src/storage_managed_file.c
  ../../components/core_storage/src/storage_path.c
  ../../components/core_storage/src/storage_app_api.c)
target_link_libraries(test_app_shell_state PRIVATE Threads::Threads)
nomi_add_host_test(test_core_ui_scope
  test_core_ui_scope.c
  fake_ui_port.c
  ../../components/core_ui/src/ui_scope.c
  ../../components/core_ui/src/ui_screen.c)
target_link_libraries(test_core_ui_scope PRIVATE Threads::Threads)
nomi_add_host_test(test_core_ui_theme
  test_core_ui_theme.c
  ../../components/core_ui/src/ui_theme_table.c)
nomi_add_host_test(test_core_time_calc
  test_core_time_calc.c
  ../../components/core_time/src/time_calc.c)
nomi_add_host_test(test_core_time_lunar
  test_core_time_lunar.c
  ../../components/core_time/src/time_lunar.c)
nomi_add_host_test(test_core_time_service
  test_core_time_service.c
  fake_time_port.c
  ../../components/core_time/src/time_calc.c
  ../../components/core_time/src/time_lunar.c
  ../../components/core_time/src/time_service.c)
nomi_add_host_test(test_core_time_config
  test_core_time_config.c
  fake_nvs_backend.c
  fake_storage_backend.c
  fake_time_port.c
  ../../components/core_config/src/config_schema.c
  ../../components/core_config/src/config_value.c
  ../../components/core_config/src/config_core_schema.c
  ../../components/core_config/src/config_engine.c
  ../../components/core_config/src/config_json.c
  ../../components/core_config/src/config_apps_state.c
  ../../components/cjson/cJSON.c
  ../../components/core_storage/src/storage_nvs.c
  ../../components/core_storage/src/storage_managed_file.c
  ../../components/core_storage/src/storage_path.c
  ../../components/core_storage/src/storage_app_api.c
  ../../components/core_time/src/time_calc.c
  ../../components/core_time/src/time_lunar.c
  ../../components/core_time/src/time_service.c
  ../../components/core_time/src/time_config.c)
nomi_add_host_test(test_core_net_validate
  test_core_net_validate.c
  ../../components/core_net/src/net_validate.c)

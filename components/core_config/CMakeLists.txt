idf_component_register(
    SRCS
        "src/config_schema.c"
        "src/config_value.c"
        "src/config_core_schema.c"
        "src/config_json.c"
        "src/config_engine.c"
        "src/config_apps_state.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
    REQUIRES core_common
    PRIV_REQUIRES core_storage cjson)

# Core config's internal header includes core_storage's private contract.
# Keep it private to this component rather than publishing private_include.
target_include_directories(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../core_storage/private_include")

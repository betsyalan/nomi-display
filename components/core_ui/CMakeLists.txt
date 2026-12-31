idf_component_register(
    SRCS "src/ui_scope.c" "target/ui_port_esp.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
    REQUIRES core_common)

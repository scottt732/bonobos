idf_component_register(
    SRCS "release.cpp" "releases.cpp"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    PRIV_REQUIRES app_host app_services esp_app_format esp_timer flash_files github host_link updater)

idf_component_register(
    SRCS "updater.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES app_update bootloader_support esp_app_format)

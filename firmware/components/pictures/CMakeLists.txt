idf_component_register(
    SRCS "picture_decoder.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_driver_jpeg esp_timer)

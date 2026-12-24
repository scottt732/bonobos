idf_component_register(
    SRCS "esp_lcd_touch_cst9217.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_lcd
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c)

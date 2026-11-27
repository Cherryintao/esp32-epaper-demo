idf_component_register(
    SRCS "epaper_driver.c" "epaper_waveform.c" "epaper_text.c"
    EMBED_FILES "fonts/font16.bin"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_spi esp_driver_gpio esp_timer driver
)

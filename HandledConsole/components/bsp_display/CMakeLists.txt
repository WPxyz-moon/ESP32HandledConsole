idf_component_register(
    SRCS "display.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_lcd esp_driver_spi esp_driver_ledc esp_driver_gpio esp_timer heap
    PRIV_REQUIRES bsp_board
)

# Wokwi has no ST7789 model; build a simulation variant that drives the
# wokwi-ili9341 part with the ILI9341 panel driver instead.
if(WOKWI_SIM)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BSP_DISPLAY_ILI9341=1)
endif()

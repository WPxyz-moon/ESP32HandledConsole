idf_component_register(
    SRCS "ui_core.c"
    INCLUDE_DIRS "include"
    REQUIRES lvgl bsp_display bsp_input esp_timer
)

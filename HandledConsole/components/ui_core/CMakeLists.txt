idf_component_register(
    SRCS "ui_core.c" "ui_font_cjk_16.c"
    INCLUDE_DIRS "include"
    REQUIRES lvgl bsp_display bsp_input esp_timer
)

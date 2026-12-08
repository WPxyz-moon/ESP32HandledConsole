idf_component_register(
    SRCS "main.c" "ui_launcher.c" "ui_settings.c" "ui_nav.c"
         "ui_theme.c" "ui_theme_select.c" "ui_status_bar.c"
         "ui_display.c" "ui_audio.c" "ui_wifi.c" "ui_system.c"
         "ui_download.c" "ui_input.c"
    INCLUDE_DIRS "."
    REQUIRES bsp_board bsp_display bsp_input bsp_storage bsp_audio ui_core
             svc_event svc_settings app_core svc_ota svc_fw_role svc_system
             svc_net esp_hw_support
)
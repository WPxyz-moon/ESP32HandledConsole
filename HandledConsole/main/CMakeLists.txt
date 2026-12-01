idf_component_register(
    SRCS "main.c" "ui_launcher.c" "ui_settings.c" "ui_nav.c"
         "ui_theme.c" "ui_theme_select.c"
    INCLUDE_DIRS "."
    REQUIRES bsp_board bsp_display bsp_input bsp_storage ui_core
             svc_event svc_settings app_core svc_ota svc_fw_role svc_system
)

idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES bsp_board bsp_storage svc_event svc_settings svc_net
             app_core svc_ota svc_fw_role svc_system
             bsp_display bsp_input ui_core ai_core
)

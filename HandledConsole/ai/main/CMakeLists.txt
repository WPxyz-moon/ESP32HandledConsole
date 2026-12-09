idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES
        bsp_board
        bsp_display
        bsp_input
        bsp_imu
        bsp_audio
        bsp_storage
        bsp_power
        ui_core
        svc_event
        svc_settings
        svc_net
        svc_ota
        svc_fw_role
        svc_system
        app_core
        ai_core
        ai_provider
)

idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES
        game_core
        bsp_board
        bsp_display
        bsp_input
        bsp_audio
        bsp_storage
        bsp_power
        svc_settings
        svc_ota
        svc_system
        svc_fw_role
)

idf_component_register(
    SRCS "net_service.c" "net_provision.c"
    INCLUDE_DIRS "include" "."
    PRIV_REQUIRES
        esp_wifi
        esp_netif
        esp_event
        esp_http_server
        esp_timer
        esp_hw_support
        lwip
        nvs_flash
        svc_event
        svc_settings
)

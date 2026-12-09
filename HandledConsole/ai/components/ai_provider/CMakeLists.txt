idf_component_register(
    SRCS "src/ai_provider.c" "src/ai_http.c" "src/ai_ws.c" "src/ai_xz.c"
    INCLUDE_DIRS "include" "src"
    REQUIRES
        esp_http_client
        esp_websocket_client
        esp-tls
        mbedtls
        json
        svc_settings
        freertos
        esp_timer
)

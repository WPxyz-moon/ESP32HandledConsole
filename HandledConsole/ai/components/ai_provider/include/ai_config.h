#pragma once

/*
 * AI firmware external-service configuration.
 *
 * Fill these values before flashing when using the official XiaoZhi service.
 * Everything here is a compile-time default; no runtime API-key UI exists in
 * the AI firmware (the factory UI only writes ai.tls_skip).
 *
 * Official XiaoZhi flow:
 *   1. Register the device / create an agent in the XiaoZhi console.
 *   2. Put the OTA URL and board type below.
 *   3. The WebSocket URL + token are returned by the OTA endpoint and stored
 *      in RAM; AI_XIAOZHI_TOKEN is only a fallback for self-hosted servers.
 *
 * The LLM key (DeepSeek) belongs to the XiaoZhi agent configuration and is
 * NOT stored on this device. AI_DEEPSEEK_API_KEY is reserved for a future
 * device-direct text mode.
 */

/* ===== Official XiaoZhi (fill these) ===== */
#define AI_XIAOZHI_OTA_URL      "https://api.tenclass.net/xiaozhi/ota/"
#define AI_XIAOZHI_WS_URL       ""   /* fallback wss://... when OTA is not used */
#define AI_XIAOZHI_TOKEN        ""   /* fallback Bearer token (official: from OTA) */
/* Identity sent to the official OTA endpoint. The physical board is still
 * configured by board_config.h; this value only selects the service-side
 * board profile. Custom/self-hosted servers may use a different stable type. */
#define AI_DEVICE_BOARD         "bread-compact-wifi"
#define AI_DEVICE_NAME          "ESP32-S3 Handheld"

/* Reserved for a future device-direct DeepSeek text path. */
#define AI_DEEPSEEK_API_KEY     ""

/* Optional debug fallback: if net.ssid is empty, persist these once on boot.
 * Leave empty in normal use; the factory UI owns Wi-Fi provisioning. */
#define AI_WIFI_SSID            ""
#define AI_WIFI_PASS            ""

/* ===== TLS ===== */
/* 1 = skip certificate verification (default, demo/school networks).
 * 0 = verify with esp_crt_bundle and require SNTP time sync. */
#define AI_TLS_INSECURE_DEFAULT 1

/* ===== Audio ===== */
#define AI_AUDIO_SAMPLE_RATE    16000
#define AI_OPUS_FRAME_MS        60
#define AI_OPUS_BITRATE         16000

/* ===== Protocol ===== */
#define AI_APP_VERSION          "0.1.0"
#define AI_OTA_TIMEOUT_MS       8000
#define AI_WS_CONNECT_TIMEOUT_MS 15000

# AI 固件（ota_1）

单屏宠物 + 字幕 + PTT 语音 + IMU 互动，运行在 `ota_1`（偏移 `0x810000`，4MB）。

## 1. 烧录前配置

编辑 **[components/ai_provider/include/ai_config.h](components/ai_provider/include/ai_config.h)**：

| 字段 | 必填 | 说明 |
|---|---|---|
| `AI_XIAOZHI_OTA_URL` | **是** | 官方 XiaoZhi OTA 地址，例如 `https://api.tenclass.net/xiaozhi/ota/` |
| `AI_DEVICE_BOARD` | **是** | 官方控制台要求的 board type |
| `AI_XIAOZHI_WS_URL` | 否 | 自建/固定 `wss://` 时使用；官方由 OTA 返回 |
| `AI_XIAOZHI_TOKEN` | 否 | 自建/固定 token 时使用；官方由 OTA 返回 |
| `AI_WIFI_SSID` / `AI_WIFI_PASS` | 否 | **调试用**：NVS 无 `net.ssid` 时写入一次 |
| `AI_TLS_INSECURE_DEFAULT` | 否 | 默认 `1`（跳过证书校验）；正式环境设 `0` |
| `AI_DEEPSEEK_API_KEY` | 否 | **预留**，官方链路不使用 |

> **DeepSeek API Key 不填在固件里。** 官方 XiaoZhi 的 ASR/LLM/TTS 在服务端完成，
> 在 XiaoZhi 控制台把 agent 的 LLM 配成 DeepSeek；设备只保存 OTA 返回的
> WebSocket 地址与 token。
>
> 正式的网络配置由主系统 UI 完成（`main/ui_wifi.c` 写入 `net.ssid/pass`）；
> `AI_WIFI_SSID/PASS` 仅用于没有 factory 配网页时单独验证 AI 固件。

## 2. 构建

```powershell
cd HandledConsole/ai
idf.py set-target esp32s3
idf.py build
idf.py size
```

实测 `ai.bin` 约 **1.62MB**（4MB 分区剩余约 61%）。

## 3. 烧录

先烧 factory（bootloader / 分区表 / factory），再写 `ota_1`：

```powershell
cd HandledConsole/ai
python -m esptool --chip esp32s3 -p COM3 -b 921600 `
  write_flash 0x810000 build/ai.bin
```

**不要**在 `ai/` 目录直接 `idf.py flash`，否则会把 AI 镜像写到 factory 偏移。

主系统 Launcher 选择“AI 助手”会切到 `ota_1`；AI 内 `START+B` 1.5s 返回 factory。

## 4. 串口

控制台使用 **USB Serial/JTAG**（不是 UART0；GPIO43/44 是 LCD 引脚）：

```powershell
idf.py -p COM3 monitor
```

## 5. 首次验证

1. 填 `AI_XIAOZHI_OTA_URL`、`AI_DEVICE_BOARD`；
2. 填调试 Wi-Fi（或先在 factory 配网）；
3. 烧录并启动，屏幕显示宠物与“Wi-Fi / AI”状态；
4. 若官方返回激活码，屏幕会显示，按 XiaoZhi 控制台提示激活；
5. 长按 A 说话，B 打断，UP/DOWN 调音量。

设计、协议与验收见 [09-AI固件设计.md](../../docs/09-AI固件设计.md)。

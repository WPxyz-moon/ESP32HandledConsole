# Firmware · Stage 0 Skeleton

三个独立 ESP-IDF 工程，共享 `components/`：

```text
HandledConsole/
  CMakeLists.txt     # factory 主系统工程
  main/              # factory 应用入口
  components/        # bsp_* 驱动、svc_fw_role、svc_event、svc_ota、
                     # svc_system、svc_settings、svc_net、app_core
  game/              # 游戏系统（ota_0）
  ai/                # AI 系统（ota_1）
  partitions.csv     # 16MB 分区表
```

Stage 0 只验证：

- 三个工程都能编译、烧录；
- 共享组件能同时编进三个固件；
- `factory → game → ai → factory` 分区切换可用；
- 串口能看到当前分区、PSRAM 大小、事件总线收发。

## BSP 驱动层（阶段 1）

`components/bsp_*` 已实现并可编译：

| 组件 | 内容 |
|---|---|
| `bsp_board` | 早期初始化 + 完整 bring-up 顺序：NVS、屏、键、IMU、音频、存储、电源 |
| `bsp_display` | ST7789 240×240、SPI2 DMA、背光 LEDC、初始化重试 3 次 |
| `bsp_input` | 8 键中断 + 20 ms 消抖 + 长按 + 100 ms 重复 |
| `bsp_imu` | LSM6DS3TR-C I2C 轮询；连续 3 次失败复位 I2C |
| `bsp_audio` | I2S0 麦克风 + I2S1 功放、环形缓冲、音量/采样率 |
| `bsp_storage` | NVS / microSD / assets SPIFFS，SD 启动重试 3 次 |
| `bsp_power` | LED 与 Light Sleep 接口 |

`bsp_board_init()` 会依次初始化以上模块，但**不点亮背光**；应用在显示第一帧后
调用 `bsp_display_set_backlight()`。如果固件只用部分外设，可直接调用单独的
`bsp_*_init()`，不经过 `bsp_board_init()`。

控制台固定使用 **USB Serial/JTAG（GPIO19/20）**。UART0 的 GPIO43/44 是
LCD_DC/LCD_BL，不能再用来打日志。驱动接口与验收见
[06-驱动层设计](../docs/06-驱动层设计.md)。

## 网络服务（阶段 1.5）

`components/svc_net` 是公共接口层，负责 Wi-Fi STA、退避重连、SNTP 与 SoftAP
配网：

- 热点名 `ESP32-Handheld-XXXX`，配置页 `http://192.168.4.1`；
- 凭据写 `hcfg` 的 `net.ssid` / `net.pass`，Wi-Fi 驱动使用 `WIFI_STORAGE_RAM`；
- 状态通过 `EVT_NET` 上报，应用层调用 `net_service_*`，不直接包含 `esp_wifi.h`；
- 配网 5 分钟无操作自动结束；连接超时 15 秒，失败按 1/2/4/…/30 秒退避。

AI 固件已在 `app_main` 中调用 `net_service_init()` / `net_service_start()`，
初始化失败时继续离线运行。接口与契约见
[07-共用层与契约](../docs/07-共用层与契约.md)。

## 游戏固件（阶段 2）

`game/` 已从 Stage 0 骨架接入公共 BSP，并加入第一版游戏框架：

```text
game/components/
├── game_core/       ROM 浏览器、UI、输入、视频、音频、存档、设置、状态机
└── emu/             模拟器门面 + nofrendo 默认后端 + stub 回归后端
```

- 启动时初始化 NVS、显示、按键、音频、SD、电源；
- 从 `/sdcard/roms/nes` 扫描 ROM，方向键选择、A 加载、B 重扫、START 退出；
- **默认使用 nofrendo** 运行真实 NES 游戏，输出 240×240 画面和 44.1kHz 音频；
- 长按 START 暂停，`START+B` 1.5s 退出并切回 factory；
- 电池 SRAM 存档到 `/sdcard/saves/nes/<rom>.sav`，加载 ROM 时自动恢复；
- `emu_stub` 保留为回归后端，可用 `CONFIG_EMU_BACKEND_STUB` 切换；
- 音量/亮度存 `game.*` NVS key；即时存档暂未实现。

设计与文件职责见 [08-游戏固件设计](../docs/08-游戏固件设计.md) 和
[软件层级图](../docs/软件层级图.svg)。

### AI 固件（阶段 3）

`ai/` 已实现单屏宠物、字幕、PTT 语音与 IMU 互动：

- 程序化星芒宠物（8 种表情）、两行字幕、Wi-Fi/会话状态；
- 官方 XiaoZhi OTA 激活 + `wss` 握手 + Opus 编解码；
- A 短按/长按、B 打断、UP/DOWN 音量、`START+B` 返回 factory；
- 冻结配置在 `ai/components/ai_provider/include/ai_config.h`。

**烧录前必填**：`AI_XIAOZHI_OTA_URL`、`AI_DEVICE_BOARD`。

调试 Wi-Fi 可填 `AI_WIFI_SSID/PASS`；正式由主系统 UI 配网。

**DeepSeek Key 配在 XiaoZhi 控制台 agent，不在固件里。**

```powershell
cd HandledConsole/ai
idf.py build
python -m esptool --chip esp32s3 -p COM3 -b 921600 write_flash 0x810000 build/ai.bin
```

详见 [ai/README.md](ai/README.md) 与 [09-AI固件设计](../docs/09-AI固件设计.md)。

构建与烧录：

```powershell
cd HandledConsole/game
idf.py set-target esp32s3
idf.py build

# 先烧 factory，再按 ota_0 偏移写 game.bin
cd ..
idf.py -p COM3 flash
python -m esptool --chip esp32s3 -p COM3 -b 921600 write_flash 0x410000 game/build/game.bin
```

## VS Code

用 VS Code **直接打开 `HandledConsole` 文件夹**作为工作区，不要打开仓库根目录。

ESP-IDF 扩展把当前工作区根目录当成工程目录；如果打开的是仓库根目录，它会执行：

```text
cmake -S D:\Develop\Porjects\ESP32HandledConsole ...
```

于是报 `source directory ... does not appear to contain CMakeLists.txt`。打开 `HandledConsole` 后，`-S` 才会指向包含 `CMakeLists.txt` 的目录。

`game` / `ai` 是独立工程，分别在 VS Code 里打开 `HandledConsole/game`、`HandledConsole/ai` 编译。

## Wokwi 仿真屏幕（无物理屏幕时）

工程目录已提供 [wokwi.toml](wokwi.toml) 和 [diagram.json](diagram.json)，可用
Wokwi for VS Code 运行 factory 固件并显示 240×240 UI：

1. 用 VS Code 打开 `HandledConsole` 文件夹；
2. 先按正常流程配置过 `esp32s3` 构建（存在 `sdkconfig`）；
3. 构建 Wokwi 仿真固件（使用 ILI9341 驱动，输出到独立目录 `build-wokwi/`）：
   ```powershell
   idf.py -B build-wokwi -D WOKWI_SIM=1 build
   ```
4. 打开 `diagram.json`，点 Wokwi 的 **Start Simulator**（或命令面板执行
   `Wokwi: Start Simulator`）；
5. 用图中的 8 个按键操作：`CTRL` 切换焦点，`A` 确认，方向键调节滑块/主题，
   `B` 在主题页返回。

限制：

- Wokwi 没有 ST7789 模型，仿真构建通过 `WOKWI_SIM=1` 改用 `esp_lcd_ili9341`
  驱动 `wokwi-ili9341`；真实硬件仍用 `idf.py build` 生成 ST7789 版本；
- `wokwi.toml` 只加载 factory 镜像，**不要在 Wokwi 里点“游戏 / AI 助手”切换分区**；
- Wi-Fi 配网、I2S 音频、IMU、BLE 不能真实验证，仅适合查看 UI/按键导航；
- 芯片配置使用 USB Serial/JTAG（与工程 `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG` 一致）。

## 构建

每个工程独立构建：

```powershell
cd HandledConsole
idf.py set-target esp32s3
idf.py build

cd game
idf.py set-target esp32s3
idf.py build

cd ../ai
idf.py set-target esp32s3
idf.py build
```

## 烧录

先烧 `factory`（会写入 bootloader、分区表和 factory 应用）：

```powershell
cd HandledConsole
idf.py -p COM5 flash monitor
```

`game` / `ai` 用 esptool 按分区偏移写入，**不要用 `idf.py flash`**，否则会覆盖 `factory`：

```powershell
esptool.py --chip esp32s3 -p COM5 -b 921600 write_flash 0x410000 game/build/game.bin
esptool.py --chip esp32s3 -p COM5 -b 921600 write_flash 0x810000 ai/build/ai.bin
```

如果 `esptool.py` 不在 PATH，使用 `python -m esptool`。

## 预期日志

```text
I (xxx) factory: ==== ESP32-S3 Handheld Rev.A boot ====
I (xxx) factory: running partition: factory
I (xxx) factory: event bus ok, type=0
I (xxx) app_manager: started app: skeleton
I (xxx) ota_manager: boot partition set to ota_0, restarting
I (xxx) game: ==== ESP32-S3 Handheld Rev.A boot ====
...
I (xxx) ai: ==== ESP32-S3 Handheld Rev.A boot ====
...
```

## 固件切换

- **factory**：Launcher 选择“游戏 / AI 助手” → `esp_ota_set_boot_partition()` + 重启；
- **AI**：`START+B` 按住 1.5s → 保存宠物状态 → 切回 factory；
- **game**：长按 START 打开暂停菜单，选择退出 → 切回 factory。

`ai/` 已移除 Stage 0 的 `AUTO_SWITCH` 自动跳转；`factory` / `game` 仍按各自菜单切换。

## 注意

- 三个工程必须使用同一份 `HandledConsole/partitions.csv`。
- `sdkconfig`、`build/` 不提交；`sdkconfig.defaults` 提交。
- 本阶段不初始化屏幕、按键、音频；这些在 Stage 1 加。
- 当前硬件无电量计，固件不做电量显示、低电保护和充电状态显示。

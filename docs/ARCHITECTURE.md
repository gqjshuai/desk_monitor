# 项目架构文档（唯一事实源）：desk_monitor

> **致 AI 协作者：** 本文档是 `desk_monitor` 的最高技术规范。所有未在此列出的引脚、外设地址、库版本、屏幕分辨率和接口签名，**严禁猜测或自行编造**，必须先与本地代码或开发者核对确认。

---

## 1. 项目概况与技术栈
- **项目名称：** `desk_monitor`（桌面环境与天气监控仪）
- **产品目标：** 脱离电脑独立运行的智能桌面终端，支持网页配网与参数掉电保存，实时显示本地时间、城市、室内温湿度、室外天气与本机 IP；以原型验证为起点，逐步重构为稳定、可长期通电、可商业售卖的硬件产品。
- **当前阶段：** 已完成 Step 9 多文件重构，当前固件基线 **`0.9.0-step9.3`**。`include/`、`src/drivers/`、`src/services/`、`src/app/` 分别对应基础契约、硬件驱动、系统服务和应用业务四层，Arduino 由极简 `src/main.cpp` 接入。下一阶段为稳定性加固与产品功能迭代。
- **主控芯片 / 开发板：** `ESP32-S3-N16R8`（16MB Flash + 8MB Octal PSRAM，板载 `CH343P` USB 转串口芯片）
- **开发框架与构建工具：** VS Code + PlatformIO + Arduino Framework
- **核心依赖库：** 以下为本地 PlatformIO 环境 `4d_systems_esp32s3_gen4_r8n16` 中实际安装的版本（以 `.pio/libdeps` 内库元数据为准）。`platformio.ini` 未对前四项指定版本，后两项分别使用 `^2.0.17` 和 `^7.0.0` 范围；以下实装版本不代表构建配置已锁定。
  - `Adafruit SSD1306` **2.5.17** — OLED 显示驱动（兼容 SSD1315）
  - `Adafruit GFX Library` **2.0.0** — 底层图形与文字绘制
  - `Adafruit SHT31 Library` **2.2.2** — SHT30 温湿度传感器驱动
  - `Adafruit AHTX0` **2.0.6** — 在 SHT30 不可用时探测 `0x38`，初始化成功后用于采样
  - `WiFiManager` **2.0.17** — 门户（Captive Portal）配网服务
  - `ArduinoJson` **7.4.3** — Open-Meteo 天气 API 的 JSON 数据解析
  - **已安装且由当前驱动使用的传递依赖：** `Adafruit BusIO` **1.17.4**、`Adafruit Unified Sensor` **1.1.15**。仅因依赖声明安装、未用于当前固件的库不列入使用清单。
- **外部云端依赖：**
  - **NTP 服务（`src/services/cloud_sync.cpp`）：** `ntp.aliyun.com`、`pool.ntp.org`、`time.nist.gov`（按配置顺序）；显示时区为 UTC+08:00，夏令时偏移为 0。首次检测到 Wi-Fi 联网及断线后重新联网时调用 `configTime()` 启动 SNTP。应用无独立对时定时器；本地 ESP32-S3 SDK 的默认后台同步间隔为 3 小时（`CONFIG_LWIP_SNTP_UPDATE_DELAY=10800000` ms）。每 250 ms 随屏幕刷新读取本地时间（`getLocalTime()` 的超时参数为 10 ms），不等于向 NTP 发请求。
  - **天气接口（`src/services/cloud_sync.cpp`）：** Open-Meteo 明文 HTTP GET，URL 模板 `http://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s&current=temperature_2m,weather_code`，经纬度取自 `app_config_t`；保留 DNS 预检，连接和读取超时各 10 秒。GET 前调用 `http.useHTTP10(true)`，用 `deserializeJson(doc, http.getStream())` 流式解析。仅当 `current.temperature_2m` 为有限数值、`current.weather_code` 为可读整数且输出缓冲有效时更新室外缓存；失败保留上次有效数据。新联网或提交配网参数后等 2 秒首拉（须在线）；成功间隔 10 分钟；仅在 Wi-Fi 在线且请求失败时按 15 秒间隔重试，断连时暂停请求。

---

## 2. 硬件接线与资源映射表
> 已将软件使用的外设引脚与 I2C 地址收口至 `include/config.h`，严禁在业务或驱动实现中散落硬编码。板载调试通道与系统保留引脚见下表，不得挪用。

| 外设 / 模块 | 型号 / 通信协议 | 物理引脚 / 总线地址 | 备注与硬件限制 |
|---|---|---|---|
| **I2C0 总线** | 硬件 I2C | `SDA = GPIO4`, `SCL = GPIO5` | 挂接显示屏与温湿度传感器，避免总线高频争用 |
| **OLED 显示屏** | `SSD1315` / I2C | 共用 I2C0，优先使用 `0x3C`，探测不到时尝试 `0x3D` | 分辨率 **128 × 64 像素**；`Adafruit_SSD1306` 兼容驱动以 `periphBegin=false` 初始化，工程代码仅由 `src/drivers/i2c_bus.cpp` 调用 `Wire.begin()`。直接写入 `SSD1306_SETCONTRAST`（`0x81`），高亮 `OLED_CONTRAST_NORMAL = 0xCF`，低亮 `OLED_CONTRAST_DIM = 0x18`。严禁调用 `display.dim()`，其低亮分支写入 `0x00` 会导致 SSD1315 黑屏。 |
| **温湿度传感器** | `SHT30` / I2C | 共用 I2C0，SHT30 地址 `0x44`；备用 AHTX0 地址 `0x38` | 优先初始化 SHT30，失败后尝试 AHTX0 |
| **功能/配网按键** | GPIO 输入 | `GPIO0`（板载 BOOT 键） | 内部上拉、低电平触发；**注意 `GPIO0` 为 Strapping 引脚，上电瞬间拉低会进入下载模式**，商业量产改板建议迁移至普通 GPIO |
| **串口烧录/调试** | `CH343P` UART0 | `GPIO43 (TX)`, `GPIO44 (RX)` | 板载日志与下载通道，**严禁挪作普通外设引脚** |
| **系统保留引脚（禁碰）** | USB / Flash / Octal PSRAM | `GPIO19, GPIO20`（原生 USB）；`GPIO26~37`（Flash 与 Octal PSRAM 占用） | **严禁分配给任何外部器件**，否则会导致启动崩溃或 PSRAM 异常 |

---

## 3. 目录结构与分层依赖规则

当前固件代码与头文件共 **23 个**：`include/` 4 个、`src/drivers/` 8 个、`src/services/` 6 个、`src/app/` 4 个、`src/main.cpp` 1 个。下列结构另列相关文档和构建配置。

```text
desk_monitor/
├── docs/
│   └── ARCHITECTURE.md
├── include/
│   ├── app_state.h
│   ├── config.h
│   ├── err_codes.h
│   └── logger.h
├── src/
│   ├── drivers/
│   │   ├── button_driver.cpp
│   │   ├── button_driver.h
│   │   ├── env_sensor.cpp
│   │   ├── env_sensor.h
│   │   ├── i2c_bus.cpp
│   │   ├── i2c_bus.h
│   │   ├── oled_driver.cpp
│   │   └── oled_driver.h
│   ├── services/
│   │   ├── cloud_sync.cpp
│   │   ├── cloud_sync.h
│   │   ├── net_portal.cpp
│   │   ├── net_portal.h
│   │   ├── nvs_store.cpp
│   │   └── nvs_store.h
│   ├── app/
│   │   ├── app_controller.cpp
│   │   ├── app_controller.h
│   │   ├── ui_view.cpp
│   │   └── ui_view.h
│   └── main.cpp
└── platformio.ini
```

**单向依赖规则（工程内依赖）：**

1. `src/main.cpp` 共 10 行；除 `<Arduino.h>` 外，仅包含 `app/app_controller.h`，将 `setup()` / `loop()` 转发给 `app_init()` / `app_loop()`。
2. `src/app/app_controller.*` 调用驱动、服务和 `src/app/ui_view.h`，不直连外设、网络或存储库。
3. `src/app/ui_view.*` 只依赖基础契约和 `src/drivers/oled_driver.h`；网络状态和 IP 文本由调用方传入，不依赖网络、存储或传感器接口。
4. `src/services/*` 依赖基础契约和系统、存储或网络库；严禁反向依赖驱动或业务层、操作 OLED、按键、I2C 或调用 `ESP.restart()`。
5. `src/drivers/*` 可使用基础契约、底层硬件库和内部 `i2c_bus.h`；严禁反向依赖服务或业务层，不得引入网络、NVS、业务文案或重启逻辑。

---

## 4. 模块职责与对外接口

| 层级 | 模块位置 | 职责与实现约束 |
|---|---|---|
| 基础契约 | `include/config.h` | 统一管理版本、日志级别、引脚及地址、对比度、周期、按键阈值、超时、NVS 键和定长缓冲区。 |
| 基础契约 | `include/err_codes.h` | 统一错误码枚举 `err_code_t` 和 `err_code_to_str()`。 |
| 基础契约 | `include/logger.h` | `LOG_INIT(baud)` 初始化串口；`LOG_E(tag, fmt, ...)`、`LOG_W(tag, fmt, ...)`、`LOG_I(tag, fmt, ...)`、`LOG_D(tag, fmt, ...)` 基于 `Serial.printf`、不主动构造 `Arduino String`、按 `APP_LOG_LEVEL` 编译期裁剪（默认 3，INFO）。长日志（格式化结果达到 64 字节及以上）可能分配临时堆内存。 |
| 基础契约 | `include/app_state.h` | 定义 `sensor_type_t`、`app_config_t`、`app_state_t` 及内联初始化函数；城市、经纬度、时间与天气文本使用定长 `char[]`。`btn_hold_ms` 是供 UI 读取的按压时长快照，不是驱动计时起点。 |
| 硬件驱动 | `src/drivers/i2c_bus.h` / `i2c_bus.cpp` | 工程内独占 I2C0 初始化，仅尝试一次；初始化成功后才探测地址。 |
| 硬件驱动 | `src/drivers/oled_driver.h` / `oled_driver.cpp` | 私有静态 `Adafruit_SSD1306` 实例，提供初始化、亮度、清屏、文字、水平线、提交原语，不决定页面内容。 |
| 硬件驱动 | `src/drivers/env_sensor.h` / `env_sensor.cpp` | 优先 SHT3X，备用 AHTX0；检查 AHTX0 读取返回值与两路采样的 `isnan()`，失败时两路输出均为 `NAN`。 |
| 硬件驱动 | `src/drivers/button_driver.h` / `button_driver.cpp` | 轮询低有效 BOOT 键，输出 `btn_event_t` 和 `btn_snapshot_t`；私有 `s_long_fired` 防止长按重发和松手误判短按。 |
| 系统服务 | `src/services/nvs_store.h` / `nvs_store.cpp` | `deskmon` 下的字符串键 `city`、`lat`、`lon`（默认 `Shanghai`、`31.23`、`121.47`）和布尔键 `dim`（默认 `false`）。通过定长 `getString(key, buf, len)` 读取，不创建临时 `String`；写入逐项检查返回值，失败记录 `freeEntries()`，成功后关闭并只读重开，四项回读全一致才报告成功。 |
| 系统服务 | `src/services/net_portal.h` / `net_portal.cpp` | 三个静态 `WiFiManagerParameter` 对象，无裸 `new`；保存回调只置私有标志，由控制器消费。门户非阻塞，Wi-Fi 连接超时 10 秒，未设门户超时。`*wm:` 调试输出由 `APP_LOG_LEVEL >= LOG_LEVEL_DEBUG` 控制；IP 格式化到调用方缓冲区，不构造 `String`。 |
| 系统服务 | `src/services/cloud_sync.h` / `cloud_sync.cpp` | 启动 SNTP，格式化本地时间；HTTP/1.0 流式解析天气 JSON，字段类型与有限值校验失败时保留旧缓存。 |
| 应用业务 | `src/app/ui_view.h` / `ui_view.cpp` | 匿名命名空间内的 `constexpr` 维护排版。单行启动页为 `Booting DeskMonitor...`；主界面自上而下为时间与城市（按住达到 400 ms 时显示重置倒计时）、室内温湿度、室外天气、IP 或配网热点提示。 |
| 应用业务 | `src/app/app_controller.h` / `app_controller.cpp` | 私有 `static app_config_t g_cfg` 与 `static app_state_t g_state` 持有上下文；编排初始化、事件及采样、天气、显示的时间戳调度。 |
| 运行入口（不另计一层） | `src/main.cpp` | Arduino 的 `setup()`、`loop()` 只转发给控制器。 |

**公开函数签名**（按对应文件分组）：

### 基础契约

```cpp
// include/err_codes.h
static inline const char *err_code_to_str(err_code_t code) {;

// include/app_state.h
static inline void app_config_set_defaults(app_config_t *cfg) {;
static inline void app_state_init(app_state_t *state) {;
```

### 硬件驱动

```cpp
// src/drivers/button_driver.h
void button_driver_init(void);;
btn_event_t button_driver_poll(uint32_t now_ms, btn_snapshot_t *out_snapshot);;

// src/drivers/env_sensor.h
err_code_t env_sensor_init(sensor_type_t *out_type);;
err_code_t env_sensor_read(float *out_temp_c, float *out_humi_pct);;
sensor_type_t env_sensor_get_type(void);;

// src/drivers/i2c_bus.h
err_code_t i2c_bus_init(void);;
bool i2c_bus_probe(uint8_t addr);;

// src/drivers/oled_driver.h
err_code_t oled_driver_init(bool initial_dim, uint8_t *out_addr);;
void oled_driver_set_dim(bool dim_mode);;
void oled_driver_clear(void);;
void oled_driver_draw_text(int16_t x, int16_t y, uint8_t text_size, const char *text);;
void oled_driver_draw_hline(int16_t x, int16_t y, int16_t w);;
void oled_driver_flush(void);;
```

### 系统服务

```cpp
// src/services/cloud_sync.h
void cloud_sync_start_ntp(void);;
bool cloud_sync_get_time_str(char *out_buf, size_t buf_len);;
err_code_t cloud_sync_fetch_weather(const app_config_t *cfg, float *out_temp_c,
                                    char *out_weather_text, size_t text_buf_len);;

// src/services/net_portal.h
err_code_t net_portal_init(const app_config_t *cfg);;
void net_portal_process(void);;
bool net_portal_consume_saved_params(app_config_t *cfg);;
bool net_portal_is_connected(void);;
bool net_portal_get_ip_str(char *out_buf, size_t buf_len);;
void net_portal_reset_credentials(void);;

// src/services/nvs_store.h
err_code_t nvs_store_load(app_config_t *cfg);;
err_code_t nvs_store_save(const app_config_t *cfg);;
```

### 应用业务与入口

```cpp
// src/app/app_controller.h
void app_init(void);;
void app_loop(void);;

// src/app/ui_view.h
void ui_view_show_boot(void);;
void ui_view_show_wifi_cleared(void);;
void ui_view_render_dashboard(const app_config_t *cfg, const app_state_t *state,
                              bool wifi_connected, const char *ip_str);;

// src/main.cpp
void setup() {;
void loop() {;
```

---

## 5. 系统运行流转与核心数据流

1. **上电初始化（`app_init()`）：** `app_config_set_defaults()` / `app_state_init()` → `LOG_INIT(SERIAL_BAUD_RATE)`（115200）→ `STARTUP_DELAY_MS`（800 ms）并打印版本 → `button_driver_init()` → `i2c_bus_init()`（失败记日志）→ `nvs_store_load()`（打开失败沿用默认值）→ `oled_driver_init()`（应用保存亮度；失败则在延时 1000 ms 的循环中停留）→ `ui_view_show_boot()` → `env_sensor_init()` 和首次 `env_sensor_read()` → `net_portal_init()`。无可用 Wi-Fi 凭据或连接失败时，WiFiManager 开启 `DeskMonitor-Setup` 热点。
2. **配网与联网检测（`app_loop()`）：** `net_portal_process()` 后读 `millis()`；消费待保存的非空表单字段，调用 `nvs_store_save()` 并重置天气首拉计时。首次检测到联网或断线后重新联网时，记录 IP、调用 `cloud_sync_start_ntp()`、重置天气首拉状态；断连时清除联网沿标志。
3. **按键事件：** `button_driver_poll()` 提供按压快照供 UI 使用。松手时，少于 50 ms 不触发，50 ms ≤ 时长 < 3000 ms 切换对比度并闭环写 NVS；保存失败时保留本次亮度并记日志。持续按住达到 3000 ms 时无需松手即显示重置页、清 Wi-Fi 凭据，延时 1200 ms 后重启；不清除 `deskmon` 应用配置。
4. **按时间戳调度：** 依次检查传感器（2000 ms）、天气（首拉 2000 ms／成功 600000 ms／在线失败 15000 ms，断连暂停）和屏幕（250 ms，读取本地时间并渲染四层界面）。调度不以延时等待周期；天气 HTTP 请求本身同步执行，受连接和读取超时约束，重启分支也有显式延时。

---

## 6. 工程规范与 AI 修改红线

1. **分层和行为兼容：** 保持第 3 节的单向依赖；结构调整与功能变更分开，避免行为回归。
2. **集中配置：** 引脚、I2C 地址、对比度、调度与按键阈值、HTTP 超时、NVS 键名统一放入 `include/config.h`。保持 `(uint32_t)(now - last) >= interval` 的无符号差值比较，防止约 49.7 天时的计时回绕造成异常。
3. **统一错误码和日志：** 延续 `err_code_t` 和 `LOG_E/W/I/D`；全 `src/` 严禁裸 `Serial.print*`，OLED 亮度遵守第 2 节的对比度约束。
4. **稳定性和 Flash 寿命：** 禁止在主循环中周期性写 NVS，严禁在 NVS 失败分支自动调用 `nvs_flash_erase()`。保留写入检查及只读回读验证；断网时保留上次有效天气，不阻止本地采样和显示。
5. **内存和网络：** 主循环高频路径以及 NVS、IP 和天气请求组装不使用 `Arduino String` 动态拼接。保留 HTTP/1.0 流式解析，禁止用 `http.getString()` 整包读取；持续维护网络超时及故障降级。
6. **后续加固：** 量产前补齐任务看门狗（Watchdog）与异常恢复、锁定 `platformio.ini` 依赖版本，并将 BOOT 功能键从 `GPIO0` 迁移至普通 GPIO。引脚、库版本、目录结构或对外接口变更须同步本文档。

---

## 7. 里程碑与演进记录
- `Step 1`：搭建 VS Code + PlatformIO 环境，验证 ESP32-S3-N16R8（CH343P）烧录与串口输出。
- `Step 2`：完成面包板硬件接线（I2C0 接 OLED 与温湿度传感器）。
- `Step 3`：完成 I2C 扫描验证，确认 `0x3C`（OLED）与 `0x44`（SHT30）。
- `Step 4`：完成室内温湿度读取与 OLED 本地显示。
- `Step 5`：完成 `loop()` 非阻塞轮询改造。
- `Step 6`：接入 WiFiManager 强制门户（Captive Portal）网页配网。
- `Step 7`：接入 NVS 掉电持久化存储，保存用户自定义参数。
- `Step 8`（历史基线 `v0.8`）：接入 NTP 网络对时与 Open-Meteo 天气 API，独立显示时间、城市、室内外温度与本机 IP。
- **Step 9.1（`0.8.1-step9.1`）：** 建立 `config.h`、`err_codes.h`、`logger.h`、`app_state.h` 四个基础契约，集中配置、引入分级日志，去除主循环高频路径中的 `String` 拼接。
- **Step 9.1.1（`0.8.2-step9.1.1`）：** 采用非零 OLED 对比度修复 SSD1315 低亮黑屏，补齐 NVS 写入检查与关闭重开回读校验。
- **Step 9.2（`0.8.3-step9.2`）：** 下沉 `i2c_bus`、`oled_driver`、`env_sensor`、`button_driver` 四个硬件模块，确立 I2C0 初始化所有权与驱动隔离边界。
- **Step 9.3（当前基线 `0.9.0-step9.3`）：** 拆出独立服务层与应用层，入口精简为 10 行；完成 HTTP/1.0 流式 JSON 解析、配网参数静态化、`*wm:` 日志收敛与 NVS 定长缓冲区读取。
- **Step 10（待规划）：** 锁定依赖版本，补齐看门狗与长期稳定性加固；新外设及交互页面按产品需求推进。
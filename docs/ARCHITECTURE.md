# 项目架构文档（唯一事实源）：desk_monitor

> **致 AI 协作者：** 本文档是 `desk_monitor` 的最高技术规范。所有未在此列出的引脚、外设地址、库版本、屏幕分辨率和接口签名，**严禁猜测或自行编造**，必须先与本地代码或开发者核对确认。

---

## 1. 项目概况与技术栈
- **项目名称：** `desk_monitor`（桌面环境与天气监控仪）
- **产品目标：** 脱离电脑独立运行的智能桌面终端，支持网页配网与参数掉电保存，实时显示本地时间、城市、室内温湿度、室外天气与本机 IP；以原型验证为起点，逐步重构为稳定、可长期通电、可商业售卖的硬件产品。
- **当前阶段：** 原型功能闭环（已完成前 8 步，**当前为单文件 `src/main.cpp` 实现**，准备进入多文件重构与产品级加固阶段）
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
  - **NTP 服务：** `ntp.aliyun.com`、`pool.ntp.org`、`time.nist.gov`（按配置顺序）；显示时区为 UTC+08:00，夏令时偏移为 0。首次检测到 Wi-Fi 联网及断线后重新联网时调用 `configTime()` 启动 SNTP。应用无独立对时定时器；本地 ESP32-S3 SDK 的默认后台同步间隔为 3 小时（`CONFIG_LWIP_SNTP_UPDATE_DELAY=10800000` ms）。每 250 ms 随屏幕刷新读取本地时间（`getLocalTime()` 的超时参数为 10 ms），不等于向 NTP 发请求。
  - **天气接口：** 对 Open-Meteo 发起明文 HTTP GET：`http://api.open-meteo.com/v1/forecast?latitude={cfgLat}&longitude={cfgLon}&current=temperature_2m,weather_code`，读取响应中 `current.temperature_2m` 和 `current.weather_code`。联网或提交配网参数后等待 2 秒首次拉取（须在线）；成功后每 10 分钟拉取，失败后每 15 秒重试。HTTP 连接和读取超时各为 10 秒。

---

## 2. 硬件接线与资源映射表
> 严禁在业务逻辑中散落硬编码引脚号与 I2C 地址，重构后须全部收口至 `include/config.h`。

| 外设 / 模块 | 型号 / 通信协议 | 物理引脚 / 总线地址 | 备注与硬件限制 |
|---|---|---|---|
| **I2C0 总线** | 硬件 I2C | `SDA = GPIO4`, `SCL = GPIO5` | 挂接显示屏与温湿度传感器，避免总线高频争用 |
| **OLED 显示屏** | `SSD1315` / I2C | 共用 I2C0，优先使用 `0x3C`，探测不到时尝试 `0x3D` | 分辨率 **128 × 64 像素**；由 `Adafruit_SSD1306` 兼容驱动 |
| **温湿度传感器** | `SHT30` / I2C | 共用 I2C0，SHT30 地址 `0x44`；备用 AHTX0 地址 `0x38` | 优先初始化 SHT30，失败后尝试 AHTX0 |
| **功能/配网按键** | GPIO 输入 | `GPIO0`（板载 BOOT 键） | 内部上拉、低电平触发；**注意 `GPIO0` 为 Strapping 引脚，上电瞬间拉低会进入下载模式**，商业量产改板建议迁移至普通 GPIO |
| **串口烧录/调试** | `CH343P` UART0 | `GPIO43 (TX)`, `GPIO44 (RX)` | 板载日志与下载通道，**严禁挪作普通外设引脚** |
| **系统保留引脚（禁碰）** | USB / Flash / Octal PSRAM | `GPIO19, GPIO20`（原生 USB）；`GPIO26~37`（Flash 与 Octal PSRAM 占用） | **严禁分配给任何外部器件**，否则会导致启动崩溃或 PSRAM 异常 |

---

## 3. 目录结构与演进蓝图

### 当前目录现状（v0.8 单文件基线）
```text
desk_monitor/
├── docs/
│   └── ARCHITECTURE.md   # 本文档（唯一事实源）
├── src/
│   └── main.cpp          # 当前全部代码均集中于此文件
└── platformio.ini        # 构建配置与依赖库声明
```

### 目标重构结构（Step 9 拆分蓝图，尚未落地）
```text
desk_monitor/
├── docs/
│   └── ARCHITECTURE.md
├── include/
│   ├── config.h          # 引脚、I2C地址、周期阈值、版本号、功能开关
│   ├── err_codes.h       # 统一错误码枚举
│   ├── logger.h          # 分级日志宏（LOG_E/W/I/D）
│   └── app_state.h       # 模块间共享的只读/受控数据结构
├── src/
│   ├── drivers/          # 硬件驱动层：OLED、SHT30、按键（只暴露动作接口，不写业务）
│   ├── services/         # 系统服务层：NVS存储、WiFiManager配网、NTP对时、Open-Meteo拉取
│   ├── app/              # 业务逻辑层：状态机调度、页面渲染策略、异常降级
│   └── main.cpp          # 极简入口：仅做初始化与非阻塞主循环调度
└── platformio.ini
```

**重构后必须遵守的单向依赖铁律：**
1. `app/` 调用 `services/` 和 `drivers/` 的 `.h` 接口；
2. `drivers/` **严禁反向依赖** `app/` 或 `services/`；
3. 声明与实现分离：`.h` 只放接口声明和数据结构，具体实现放 `.cpp`。

---

## 4. 当前功能分区清单（均位于 `src/main.cpp`）

| 逻辑分区 | 当前位置 | 核心职责 | 当前实现 |
|---|---|---|---|
| 全局配置与状态 | `src/main.cpp` | 配置、采样值、联网与调度状态 | 见下方关键全局变量；IP 通过 `WiFi.localIP()` 即时读取，不另存全局变量 |
| 传感器采集 | `src/main.cpp` | 读取室内温湿度，优先 SHT30、备用 AHTX0 | 启动时调用一次采样，随后按 `SENSOR_INTERVAL = 2000` ms 调度 |
| OLED 界面渲染 | `src/main.cpp` | 初始化 OLED 并绘制四层信息 | `DISPLAY_INTERVAL = 250` ms；自上而下为时间与城市（按住 ≥400 ms 时顶部显示重置倒计时）、室内温湿度、室外温度与天气、已联网 IP 或配网热点提示 |
| NVS 持久化存储 | `src/main.cpp` | 通过 `Preferences` 恢复与保存应用配置 | 命名空间 `deskmon`；字符串 Key：`city`（默认 `Shanghai`）、`lat`（`31.23`）、`lon`（`121.47`）；布尔 Key：`dim`（默认 `false`）。处理门户提交或短按切换亮度时写入 |
| 网络、NTP 与天气 | `src/main.cpp` | WiFiManager 门户配网、NTP 对时、HTTP 天气请求与 JSON 解析 | Wi-Fi 连接超时 10 秒（`setConnectTimeout(10)`）；配网门户非阻塞，未设置门户超时（默认不自动超时）。天气首次等待 2 秒、成功后间隔 10 分钟、失败后间隔 15 秒 |
| 主调度与按键 | `src/main.cpp` | `setup()` 初始化，`loop()` 轮询 GPIO0 并按时间戳调度 | `INPUT_PULLUP`，低电平为按下。松手时，按压不足 50 ms 忽略，50 ms ≤ 时长 < 3000 ms 切换并保存 OLED 亮度；持续低电平达到 3000 ms 时，无需松手即清除 Wi-Fi 凭据，延时 1200 ms 后重启，再由启动流程进入配网；不清空 `deskmon` 应用配置 |

**关键全局变量：**
- **驱动与服务对象：** `display`（OLED）、`sht31`、`aht`、`wm`（WiFiManager）、`prefs`（Preferences）；`paramCity`、`paramLat`、`paramLon` 指向门户自定义输入项。
- **配置与传感器选择：** `cfgCity`、`cfgLat`、`cfgLon`、`isDimMode`；`activeSensor` 为 `SensorType` 枚举（`NONE`、`SENSOR_SHT3X`、`SENSOR_AHTX0`），初始为 `NONE`。
- **采样与显示数据：** `indoorTemp`、`indoorHumi`、`outdoorTemp` 初始为 `NAN`；`outdoorWeather` 初始为 `"--"`，`timeStr` 初始为 `"--:--:--"`。
- **调度与事件：** `lastSensorTime`、`lastDisplayTime`、`lastWeatherTime` 记录任务时间；`wasWifiConnected` 用于检测新联网；`weatherOk` 记录上次天气请求结果，`firstFetchDone` 标记本轮是否已尝试首次拉取；`shouldSaveParams` 标记待处理的门户提交；`isBtnPressed` 与 `btnPressStart` 记录按键状态与起始时间。

---

## 5. 系统运行流转与核心数据流

1. **上电初始化：** 初始化串口、按键和 I2C0（`GPIO4/5`）→ 从 NVS 读取已存参数 → 初始化 OLED 并应用保存的亮度 → 依优先级探测传感器并进行首采。
2. **联网与配网：**
   - 尝试连接已保存的 Wi-Fi；无凭据或连接失败时，进入 `DeskMonitor-Setup` 热点门户。长按 `GPIO0` 则先清除 Wi-Fi 凭据并重启，再走无凭据的启动配网路径。
   - 配网回调只置标志；主循环读取门户提交的参数并写入 NVS。
3. **云端时间与天气同步：**
   - 检测到新联网时启动 SNTP，并在 2 秒后尝试首次获取天气；
   - 解析室外温度和天气码并更新内存状态；请求失败时保留上次成功数据并缩短重试间隔。
4. **常态轮询（`loop()`）：**
   - 调用 `wm.process()` 并轮询按键；用 `millis()` 时间戳调度传感器、屏幕和天气。天气请求在主循环中同步执行，清除 Wi-Fi 凭据后的重启路径也包含显式延时。

---

## 6. 工程规范与 AI 修改红线
1. **单文件向多文件演进原则：** 拆分重构时严格保持行为等价（先结构解耦、再加新功能），严禁在重构同一个任务里同时大改业务逻辑。
2. **集中配置与零魔法数字：** 引脚号、I2C 地址、采样间隔、天气拉取间隔、HTTP 超时时间必须收口为具名宏/常量，严禁散落在函数体内。
3. **统一错误码与分级日志：** 重构时引入 `err_code_t` 返回值与分级日志宏（`LOG_E/W/I/D`），逐步替换散落的裸 `Serial.println()`。
4. **产品级稳定性与寿命兜底：**
   - **保护 Flash 寿命：** 严禁在 `loop()` 中周期性写入 NVS，仅在配置实际发生变化时写入；
   - **防卡死与断网降级：** 所有 HTTP 请求与外设读写必须设超时上限；断网时允许室外数据降级显示，但本地室内温湿度与基础界面必须正常工作；
   - **防内存碎片：** 避免在 `loop()` 高频路径中反复动态拼接 `String`；
   - **长期运行兜底：** 量产前补齐看门狗（Watchdog）与异常自动恢复机制。
5. **变更守则：** 执行 `PLAN.md` 时严禁修改范围外文件；凡涉及引脚、库版本、目录结构或对外接口变动，必须同步更新本文档。

---

## 7. 里程碑与演进记录
- `Step 1`：搭建 VS Code + PlatformIO 环境，验证 ESP32-S3-N16R8（CH343P）烧录与串口输出。
- `Step 2`：完成面包板硬件接线（I2C0 接 OLED 与温湿度传感器）。
- `Step 3`：完成 I2C 扫描验证，确认 `0x3C`（OLED）与 `0x44`（SHT30）。
- `Step 4`：完成室内温湿度读取与 OLED 本地显示。
- `Step 5`：完成 `loop()` 非阻塞轮询改造。
- `Step 6`：接入 WiFiManager 强制门户（Captive Portal）网页配网。
- `Step 7`：接入 NVS 掉电持久化存储，保存用户自定义参数。
- `Step 8`（**当前基线 v0.8，单文件 `src/main.cpp`**）：接入 NTP 网络对时与 Open-Meteo 天气 API，独立显示时间、城市、室内外温度与本机 IP。
- `Step 9`（建议下一步）：在不改变现有功能行为的前提下，将单文件 `src/main.cpp` 重构拆分为标准化多文件分层架构，并引入 `config.h` 与分级日志宏。
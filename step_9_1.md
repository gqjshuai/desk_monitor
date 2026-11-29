# PLAN.md — Step 9.1：建立基础头文件契约与配置/日志/状态收口

## 1. 本次目标

在不改变任何现有功能行为与实机表现的前提下，新增 `include/` 下的四个基础契约头文件（`config.h`、`err_codes.h`、`logger.h`、`app_state.h`），并将 `src/main.cpp` 中所有硬编码参数、裸串口打印及散落全局变量收口至集中配置、分级日志宏与受控数据结构中。

---

## 2. 文件边界（严格隔离）

* **只读参考文件：**
  * `docs/ARCHITECTURE.md`（最高事实源，所有引脚、地址、周期与 NVS 键值以此为准）
  * `platformio.ini`（仅确认构建环境 `4d_systems_esp32s3_gen4_r8n16` 与现有依赖，禁止改动）
* **允许新增的文件：**
  * `include/config.h`
  * `include/err_codes.h`
  * `include/logger.h`
  * `include/app_state.h`
* **允许修改的文件：**
  * `src/main.cpp`
* **严禁触碰或新建的文件：**
  * `platformio.ini`（严禁增删库或更改版本范围）
  * `docs/ARCHITECTURE.md`（待 Step 9.1 验收通过后由人工统一同步）
  * `src/drivers/*`、`src/services/*`、`src/app/*`（本阶段严禁提前拆分业务或驱动模块）

---

## 3. 接口与数据结构契约

执行前必须先完整阅读当前 `src/main.cpp`，凡 `docs/ARCHITECTURE.md` 未注明的细节（如当前 `Serial.begin` 波特率、`Adafruit_SSD1306` 复位引脚参数、`WiFiManagerParameter` 最大输入长度、天气码映射文案长度），一律按现有 `src/main.cpp` 实值提取进 `include/config.h`，严禁臆测修改。

### 3.1 `include/config.h`（集中配置与零魔法数字）

必须包含 `#pragma once`，并收口以下全部具名宏：

```cpp
#pragma once

// ===== 固件元信息与日志开关 =====
#define APP_FW_VERSION              "0.8.1-step9.1"
#define APP_LOG_LEVEL               3  // 0:NONE 1:ERROR 2:WARN 3:INFO 4:DEBUG
// SERIAL_BAUD_RATE 必须按当前 src/main.cpp 实值提取，禁止私自更改

// ===== 硬件引脚（严禁触碰 GPIO19/20, GPIO26~37, GPIO43/44） =====
#define PIN_I2C0_SDA                4
#define PIN_I2C0_SCL                5
#define PIN_BTN_BOOT                0

// ===== OLED 配置 =====
#define OLED_WIDTH                  128
#define OLED_HEIGHT                 64
#define OLED_I2C_ADDR_PRIMARY       0x3C
#define OLED_I2C_ADDR_FALLBACK      0x3D
// OLED_RST_PIN 必须按当前 src/main.cpp 实值提取

// ===== 温湿度传感器地址 =====
#define SENSOR_SHT3X_ADDR           0x44
#define SENSOR_AHTX0_ADDR           0x38

// ===== 调度周期与按键阈值（单位：ms） =====
#define INTERVAL_SENSOR_MS          2000UL
#define INTERVAL_DISPLAY_MS         250UL
#define BTN_DEBOUNCE_MS             50UL
#define BTN_HOLD_HINT_MS            400UL
#define BTN_LONG_RESET_MS           3000UL
#define RESET_REBOOT_DELAY_MS       1200UL

// ===== Wi-Fi 与配网门户 =====
#define PORTAL_AP_NAME              "DeskMonitor-Setup"
#define WIFI_CONNECT_TIMEOUT_S      10

// ===== NTP 对时 =====
#define NTP_SERVER_1                "ntp.aliyun.com"
#define NTP_SERVER_2                "pool.ntp.org"
#define NTP_SERVER_3                "time.nist.gov"
#define NTP_GMT_OFFSET_SEC          (8 * 3600)
#define NTP_DST_OFFSET_SEC          0
#define LOCAL_TIME_TIMEOUT_MS       10

// ===== Open-Meteo 天气拉取 =====
#define WEATHER_API_URL_FMT         "http://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s&current=temperature_2m,weather_code"
#define WEATHER_FIRST_DELAY_MS      2000UL
#define WEATHER_SUCCESS_INTERVAL_MS 600000UL
#define WEATHER_RETRY_INTERVAL_MS   15000UL
#define HTTP_CONNECT_TIMEOUT_MS     10000
#define HTTP_READ_TIMEOUT_MS        10000

// ===== NVS 持久化键名与默认值（必须与 v0.8 100% 兼容） =====
#define NVS_NAMESPACE               "deskmon"
#define NVS_KEY_CITY                "city"
#define NVS_KEY_LAT                 "lat"
#define NVS_KEY_LON                 "lon"
#define NVS_KEY_DIM                 "dim"
#define DEFAULT_CITY                "Shanghai"
#define DEFAULT_LAT                 "31.23"
#define DEFAULT_LON                 "121.47"
#define DEFAULT_DIM_MODE            false

// ===== 定长字符串缓冲区大小（须确认大于等于当前 main.cpp 的最大文案与参数长度 + 1） =====
#define CFG_CITY_BUF_LEN            32
#define CFG_COORD_BUF_LEN           16
#define WEATHER_TEXT_BUF_LEN        24
#define TIME_STR_BUF_LEN            16
#define WEATHER_URL_BUF_LEN         160
```

### 3.2 `include/err_codes.h`（统一错误码枚举）

纯头文件定义，供后续 Step 9.2/9.3 驱动层与服务层统一返回：

```cpp
#pragma once

#include <stdint.h>

typedef enum {
    ERR_OK = 0,
    ERR_FAIL = -1,
    ERR_INVALID_ARG = -2,
    ERR_TIMEOUT = -3,
    ERR_NOT_FOUND = -4,
    ERR_I2C_BUS = -5,
    ERR_OLED_INIT = -6,
    ERR_SENSOR_INIT = -7,
    ERR_SENSOR_READ = -8,
    ERR_NVS_OPEN = -9,
    ERR_NVS_IO = -10,
    ERR_WIFI_DISCONNECTED = -11,
    ERR_HTTP_FAIL = -12,
    ERR_JSON_PARSE = -13
} err_code_t;

static inline const char *err_code_to_str(err_code_t code) {
    switch (code) {
        case ERR_OK:                return "OK";
        case ERR_FAIL:              return "FAIL";
        case ERR_INVALID_ARG:       return "INVALID_ARG";
        case ERR_TIMEOUT:           return "TIMEOUT";
        case ERR_NOT_FOUND:         return "NOT_FOUND";
        case ERR_I2C_BUS:           return "I2C_BUS";
        case ERR_OLED_INIT:         return "OLED_INIT";
        case ERR_SENSOR_INIT:       return "SENSOR_INIT";
        case ERR_SENSOR_READ:       return "SENSOR_READ";
        case ERR_NVS_OPEN:          return "NVS_OPEN";
        case ERR_NVS_IO:            return "NVS_IO";
        case ERR_WIFI_DISCONNECTED: return "WIFI_DISCONNECTED";
        case ERR_HTTP_FAIL:         return "HTTP_FAIL";
        case ERR_JSON_PARSE:        return "JSON_PARSE";
        default:                    return "UNKNOWN";
    }
}
```

### 3.3 `include/logger.h`（零堆分配分级日志宏）

必须基于 `Serial.printf` 实现，严禁在宏内部构造 `Arduino String`，并受 `APP_LOG_LEVEL` 编译期裁剪控制：

```cpp
#pragma once

#include <Arduino.h>
#include "config.h"

#define LOG_LEVEL_NONE   0
#define LOG_LEVEL_ERROR  1
#define LOG_LEVEL_WARN   2
#define LOG_LEVEL_INFO   3
#define LOG_LEVEL_DEBUG  4

#ifndef APP_LOG_LEVEL
#define APP_LOG_LEVEL LOG_LEVEL_INFO
#endif

#define LOG_INIT(baud) do { Serial.begin(baud); } while (0)

#define LOG_OUTPUT(level_char, tag, fmt, ...) \
    do { \
        Serial.printf("[%lu][%c][%s] " fmt "\r\n", (unsigned long)millis(), (level_char), (tag), ##__VA_ARGS__); \
    } while (0)

#if APP_LOG_LEVEL >= LOG_LEVEL_ERROR
#define LOG_E(tag, fmt, ...) LOG_OUTPUT('E', tag, fmt, ##__VA_ARGS__)
#else
#define LOG_E(tag, fmt, ...) ((void)0)
#endif

#if APP_LOG_LEVEL >= LOG_LEVEL_WARN
#define LOG_W(tag, fmt, ...) LOG_OUTPUT('W', tag, fmt, ##__VA_ARGS__)
#else
#define LOG_W(tag, fmt, ...) ((void)0)
#endif

#if APP_LOG_LEVEL >= LOG_LEVEL_INFO
#define LOG_I(tag, fmt, ...) LOG_OUTPUT('I', tag, fmt, ##__VA_ARGS__)
#else
#define LOG_I(tag, fmt, ...) ((void)0)
#endif

#if APP_LOG_LEVEL >= LOG_LEVEL_DEBUG
#define LOG_D(tag, fmt, ...) LOG_OUTPUT('D', tag, fmt, ##__VA_ARGS__)
#else
#define LOG_D(tag, fmt, ...) ((void)0)
#endif
```

### 3.4 `include/app_state.h`（配置与运行态受控数据结构）

* 只放类型定义与 `static inline` 初始化辅助函数，**严禁在头文件中定义任何全局实例变量**。
* 将原 `src/main.cpp` 中散落的全局变量收拢为 `app_config_t` 和 `app_state_t`，字符串字段统一使用定长 `char[]` 缓冲配合 `snprintf()` 写入：

```cpp
#pragma once

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "config.h"

typedef enum {
    SENSOR_NONE = 0,
    SENSOR_SHT3X,
    SENSOR_AHTX0
} sensor_type_t;

typedef struct {
    char city[CFG_CITY_BUF_LEN];
    char lat[CFG_COORD_BUF_LEN];
    char lon[CFG_COORD_BUF_LEN];
    bool is_dim_mode;
} app_config_t;

typedef struct {
    sensor_type_t active_sensor;
    float indoor_temp;
    float indoor_humi;
    float outdoor_temp;
    char outdoor_weather[WEATHER_TEXT_BUF_LEN];
    char time_str[TIME_STR_BUF_LEN];

    uint32_t last_sensor_ms;
    uint32_t last_display_ms;
    uint32_t last_weather_ms;

    bool was_wifi_connected;
    bool weather_ok;
    bool first_fetch_done;
    bool should_save_params;

    bool is_btn_pressed;
    uint32_t btn_press_start_ms;
} app_state_t;

static inline void app_config_set_defaults(app_config_t *cfg) {
    if (!cfg) {
        return;
    }
    snprintf(cfg->city, sizeof(cfg->city), "%s", DEFAULT_CITY);
    snprintf(cfg->lat, sizeof(cfg->lat), "%s", DEFAULT_LAT);
    snprintf(cfg->lon, sizeof(cfg->lon), "%s", DEFAULT_LON);
    cfg->is_dim_mode = DEFAULT_DIM_MODE;
}

static inline void app_state_init(app_state_t *state) {
    if (!state) {
        return;
    }
    state->active_sensor = SENSOR_NONE;
    state->indoor_temp = NAN;
    state->indoor_humi = NAN;
    state->outdoor_temp = NAN;
    snprintf(state->outdoor_weather, sizeof(state->outdoor_weather), "%s", "--");
    snprintf(state->time_str, sizeof(state->time_str), "%s", "--:--:--");

    state->last_sensor_ms = 0;
    state->last_display_ms = 0;
    state->last_weather_ms = 0;

    state->was_wifi_connected = false;
    state->weather_ok = false;
    state->first_fetch_done = false;
    state->should_save_params = false;

    state->is_btn_pressed = false;
    state->btn_press_start_ms = 0;
}
```

### 3.5 `src/main.cpp` 改造要求

1. 在 `src/main.cpp` 顶部引入 `config.h`、`err_codes.h`、`logger.h`、`app_state.h`，定义文件级作用域实例 `static app_config_t g_cfg;` 与 `static app_state_t g_state;`，并在 `setup()` 最早期调用 `app_config_set_defaults(&g_cfg)` 与 `app_state_init(&g_state)`。
2. 清理所有原散落全局变量（如 `cfgCity`、`cfgLat`、`cfgLon`、`isDimMode`、`activeSensor`、`indoorTemp`、`indoorHumi`、`outdoorTemp`、`outdoorWeather`、`timeStr`、`lastSensorTime`、`lastDisplayTime`、`lastWeatherTime`、`wasWifiConnected`、`weatherOk`、`firstFetchDone`、`shouldSaveParams`、`isBtnPressed`、`btnPressStart`），全部改通过 `g_cfg` / `g_state` 访问。
3. 将 `src/main.cpp` 中所有裸 `Serial.print` / `Serial.println` / `Serial.printf` 替换为 `LOG_E/W/I/D`，统一使用短模块标签（如 `"MAIN"`、`"OLED"`、`"SENS"`、`"NVS"`、`"NET"`、`"WTH"`、`"BTN"`）。
4. 对内部辅助函数（如传感器探测/读取、天气拉取、OLED 初始化等）可开始采用 `err_code_t` 作为返回值并在失败时打印 `err_code_to_str(err)`，但**严禁改变现有函数执行顺序与重试/降级逻辑**。
5. 消除 `loop()` 高频路径中的动态 `String` 拼接（时间格式化、OLED 行文本、天气 URL 组装一律改用栈上定长 `char[]` 缓冲 + `snprintf()`）；仅在与第三方库接口（如 `Preferences`、`WiFiManagerParameter`、`HTTPClient`）交互的边界处做必要的只读 `const char *` 传递。

---

## 4. 工程红线

1. **100% 行为等价：** 严禁修改 OLED 四层排版样式、字体大小、传感器降级优先级（SHT30 优先、AHTX0 备用）、Wi-Fi 连接超时、配网门户行为、SNTP 配置顺序及按键时间窗口（小于 50 ms 忽略、50 ms 至 3000 ms 切换亮度并存 NVS、按住大于等于 400 ms 顶部倒计时、按住满 3000 ms 无需松手清 Wi-Fi 凭据并延时 1200 ms 重启，且保留 `deskmon` 应用配置）。
2. **严禁破坏 NVS 兼容性：** 命名空间 `deskmon` 与键名 `city`、`lat`、`lon`、`dim` 必须与 v0.8 完全一致，烧录后须直接读取机内既有配置；严禁在 `loop()` 中周期性写 NVS。
3. **零魔法数字：** 改造后 `src/main.cpp` 中不得残留硬编码 GPIO 号、I2C 地址、时间间隔、超时阈值和 NVS 键名（OLED 绘制像素坐标可保留至 Step 9.2 驱动重构时再收口）。
4. **头文件防重定义：** `include/*.h` 中严禁出现任何非 `static`/非 `inline` 的变量或函数实体定义，必须保证被多个 `.cpp` 同时 `#include` 时无链接冲突。
5. **严禁动态内存泄漏：** 与 `WiFiManagerParameter` 相关的对象生命周期维持原样（或改为静态对象），禁止在 `loop()` 中使用 `new`/`malloc` 或反复拼接 `String`。
6. **保留编译洁净度：** 所有时间差比较必须采用无符号减法 `(uint32_t)(now - last) >= interval`，杜绝 `millis()` 49 天溢出回绕隐患。

---

## 5. 验收标准

### 5.1 编译与静态检查（Codex 本地必跑）

1. 执行 `pio run -e 4d_systems_esp32s3_gen4_r8n16`，必须 **0 Error、0 新增 Warning**。
2. 在 `src/main.cpp` 中检索 `Serial.print`、`Serial.println`、`Serial.printf`，匹配结果必须为 **0**（`Serial.begin` 仅通过 `LOG_INIT` 调用）。
3. 检查 `git status` 与 `git diff --stat`，确认仅新增 `include/{config,err_codes,logger,app_state}.h` 且仅修改 `src/main.cpp`，无越界文件改动。

### 5.2 实机回归验证（烧录后人工核对）

1. **串口日志验收：** 上电后串口输出统一格式的 `[时间戳][级别][TAG]` 日志，完整可见版本号、NVS 参数加载、OLED 地址探测（`0x3C`/`0x3D`）、传感器探测（SHT30 `0x44` 或备用 AHTX0 `0x38`）、Wi-Fi 联网/SNTP 与 Open-Meteo 首次拉取结果。
2. **NVS 兼容验收：** 直接覆盖烧录（不擦除 Flash）后，屏幕显示的 `city`、室外天气坐标与 `dim` 亮度状态与烧录前保持一致，无默认值覆盖现象。
3. **屏幕与采样验收：** OLED 四层信息排版与 v0.8 完全一致，室内温湿度每 2 秒刷新、时间与界面每 250 ms 刷新，无花屏或文字截断。
4. **按键全路径验收：**
   * 轻触小于 50 ms：无动作；
   * 短按（50 ms 至 3000 ms 松手）：立即切换 OLED 亮度，断电重启后亮度状态保持不变；
   * 持续按住大于等于 400 ms：屏幕顶部正常显示重置倒计时；
   * 持续按住满 3000 ms：无需松手即触发清除 Wi-Fi 凭据、延时 1200 ms 后重启，重启后自动拉起 `DeskMonitor-Setup` 热点，且之前保存的城市与经纬度配置未被清空。
5. **断网降级验收：** 断开路由器后，天气按 15 秒间隔重试并打印错误码日志，上次成功获取的室外天气保留不丢失，同时本地室内温湿度读取与屏幕刷新无卡顿。
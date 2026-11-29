#pragma once

// ===== 固件元信息与日志开关 =====
#define APP_FW_VERSION              "0.8.2-step9.1.1"
#define APP_LOG_LEVEL               3  // 0:NONE 1:ERROR 2:WARN 3:INFO 4:DEBUG
#define SERIAL_BAUD_RATE            115200
#define STARTUP_DELAY_MS            800UL

// ===== 硬件引脚（严禁触碰 GPIO19/20, GPIO26~37, GPIO43/44） =====
#define PIN_I2C0_SDA                4
#define PIN_I2C0_SCL                5
#define PIN_BTN_BOOT                0

// ===== OLED 配置 =====
#define OLED_WIDTH                  128
#define OLED_HEIGHT                 64
#define OLED_I2C_ADDR_PRIMARY       0x3C
#define OLED_I2C_ADDR_FALLBACK      0x3D
#define OLED_RST_PIN                -1
#define OLED_CONTRAST_NORMAL        0xCF
#define OLED_CONTRAST_DIM           0x18
#define OLED_INIT_RETRY_DELAY_MS    1000UL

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
#define PORTAL_CITY_MAX_LEN         15
#define PORTAL_LAT_MAX_LEN          12
#define PORTAL_LON_MAX_LEN          12

// ===== NTP 对时 =====
#define NTP_SERVER_1                "ntp.aliyun.com"
#define NTP_SERVER_2                "pool.ntp.org"
#define NTP_SERVER_3                "time.nist.gov"
#define NTP_GMT_OFFSET_SEC          (8 * 3600)
#define NTP_DST_OFFSET_SEC          0
#define LOCAL_TIME_TIMEOUT_MS       10

// ===== Open-Meteo 天气拉取 =====
#define WEATHER_API_HOST            "api.open-meteo.com"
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

// ===== 显示和格式化 =====
#define OLED_CITY_DISPLAY_LEN       10
#define OLED_LINE_BUF_LEN           96
#define MS_PER_SECOND               1000UL

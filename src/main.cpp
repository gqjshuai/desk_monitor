#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>  // 【掌握】HTTPS 加密网络请求客户端
#include <HTTPClient.h>        // 【熟练运用】发起 HTTP/HTTPS GET 请求的客户端
#include <WiFiManager.h>
#include <Preferences.h>       // 【熟练运用】ESP32 官方 NVS 键值存储库（掉电不丢数据）
#include <ArduinoJson.h>       // 【熟练运用】解析网络 API 返回的 JSON 数据
#include <time.h>              // 【掌握】内置时间库，配合 NTP 服务器自动校准网络时间
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_SHT31.h>
#include <Adafruit_AHTX0.h>

#include "config.h"
#include "err_codes.h"
#include "logger.h"
#include "app_state.h"

static app_config_t g_cfg;
static app_state_t g_state;

static_assert(CFG_CITY_BUF_LEN > PORTAL_CITY_MAX_LEN, "City buffer too small");
static_assert(CFG_COORD_BUF_LEN > PORTAL_LAT_MAX_LEN &&
              CFG_COORD_BUF_LEN > PORTAL_LON_MAX_LEN, "Coordinate buffer too small");
static_assert(WEATHER_URL_BUF_LEN >= sizeof(WEATHER_API_URL_FMT) + 2 * (CFG_COORD_BUF_LEN - 1) - 4,
              "Weather URL buffer too small");

Adafruit_SSD1306 display(OLED_WIDTH, OLED_HEIGHT, &Wire, OLED_RST_PIN);
Adafruit_SHT31 sht31(&Wire);
Adafruit_AHTX0 aht;
WiFiManager wm;
Preferences prefs;

// 【掌握】动态创建的自定义配网输入项（必须用全局指针，防止 setup 结束后内存销毁导致崩溃）
WiFiManagerParameter* paramCity = nullptr;
WiFiManagerParameter* paramLat  = nullptr;
WiFiManagerParameter* paramLon  = nullptr;

static void applyOledBrightness(bool dim_mode) {
  const uint8_t contrast = dim_mode ? OLED_CONTRAST_DIM : OLED_CONTRAST_NORMAL;
  display.ssd1306_command(SSD1306_SETCONTRAST);
  display.ssd1306_command(contrast);
  LOG_D("OLED", "Contrast: 0x%02X", unsigned(contrast));
}

// ==================== 4. NVS 掉电存储模块（清单第 7 项） ====================
static void loadNonemptyString(const char *key, char *value, size_t capacity) {
  if (prefs.isKey(key)) {
    const String stored = prefs.getString(key);
    if (stored.length() > 0) {
      snprintf(value, capacity, "%s", stored.c_str());
    }
  }
}

static err_code_t loadConfig() {
  if (!prefs.begin(NVS_NAMESPACE, true)) {
    LOG_W("NVS", "只读打开命名空间失败，使用默认配置 (%s)", err_code_to_str(ERR_NVS_OPEN));
    return ERR_NVS_OPEN;
  }

  loadNonemptyString(NVS_KEY_CITY, g_cfg.city, sizeof(g_cfg.city));
  loadNonemptyString(NVS_KEY_LAT, g_cfg.lat, sizeof(g_cfg.lat));
  loadNonemptyString(NVS_KEY_LON, g_cfg.lon, sizeof(g_cfg.lon));
  const bool has_dim = prefs.isKey(NVS_KEY_DIM);
  g_cfg.is_dim_mode = prefs.getBool(NVS_KEY_DIM, DEFAULT_DIM_MODE);
  prefs.end();

  LOG_I("NVS", "已加载配置 -> 城市:%s (%s,%s) | 低亮模式:%s | dim键存在:%s",
        g_cfg.city, g_cfg.lat, g_cfg.lon, g_cfg.is_dim_mode ? "开" : "关", has_dim ? "是" : "否");
  return ERR_OK;
}

template <size_t N>
static bool storedStringMatches(const char *key, const char (&expected)[N]) {
  char stored[N];
  return prefs.getString(key, stored, sizeof(stored)) > 0 && strcmp(stored, expected) == 0;
}

static err_code_t saveConfig() {
  if (!prefs.begin(NVS_NAMESPACE, false)) {
    LOG_E("NVS", "打开读写命名空间失败 (%s)", err_code_to_str(ERR_NVS_OPEN));
    return ERR_NVS_OPEN;
  }

  const size_t w_city = prefs.putString(NVS_KEY_CITY, g_cfg.city);
  const size_t w_lat = prefs.putString(NVS_KEY_LAT, g_cfg.lat);
  const size_t w_lon = prefs.putString(NVS_KEY_LON, g_cfg.lon);
  const size_t w_dim = prefs.putBool(NVS_KEY_DIM, g_cfg.is_dim_mode);
  prefs.end();

  if (w_city == 0 || w_lat == 0 || w_lon == 0 || w_dim == 0) {
    LOG_E("NVS", "写入失败 (%s) city=%u lat=%u lon=%u dim=%u",
          err_code_to_str(ERR_NVS_IO), unsigned(w_city), unsigned(w_lat), unsigned(w_lon), unsigned(w_dim));
    return ERR_NVS_IO;
  }

  if (!prefs.begin(NVS_NAMESPACE, true)) {
    LOG_E("NVS", "回读校验失败 (%s)：只读重开失败，目标dim=%d 实际dim=未知",
          err_code_to_str(ERR_NVS_IO), int(g_cfg.is_dim_mode));
    return ERR_NVS_IO;
  }

  // 反向默认值确保缺失、类型错误或读取失败都无法通过校验。
  const bool stored_dim = prefs.getBool(NVS_KEY_DIM, !g_cfg.is_dim_mode);
  const bool city_ok = storedStringMatches(NVS_KEY_CITY, g_cfg.city);
  const bool lat_ok = storedStringMatches(NVS_KEY_LAT, g_cfg.lat);
  const bool lon_ok = storedStringMatches(NVS_KEY_LON, g_cfg.lon);
  prefs.end();

  if (stored_dim != g_cfg.is_dim_mode || !city_ok || !lat_ok || !lon_ok) {
    LOG_E("NVS", "回读校验失败 (%s) 目标dim=%d 实际dim=%d（读失败时为反向默认值） city匹配=%d lat匹配=%d lon匹配=%d",
          err_code_to_str(ERR_NVS_IO), int(g_cfg.is_dim_mode), int(stored_dim), int(city_ok), int(lat_ok), int(lon_ok));
    return ERR_NVS_IO;
  }

  LOG_I("NVS", "配置已写入闪存并校验通过 -> 城市:%s (%s,%s) | 低亮模式:%s",
        g_cfg.city, g_cfg.lat, g_cfg.lon, g_cfg.is_dim_mode ? "开" : "关");
  return ERR_OK;
}

// WiFiManager 保存参数时的回调函数（只置标志位，不在回调里做耗时操作）
void onSaveParamsCallback() {
  g_state.should_save_params = true;
}

// ==================== 5. 硬件采集与天气码翻译 ====================
bool i2cExists(uint8_t addr) {
  Wire.beginTransmission(addr);
  return (Wire.endTransmission() == 0);
}

void readSensor() {
  if (g_state.active_sensor == SENSOR_SHT3X) {
    g_state.indoor_temp = sht31.readTemperature();
    g_state.indoor_humi = sht31.readHumidity();
  } else if (g_state.active_sensor == SENSOR_AHTX0) {
    sensors_event_t hEvent, tEvent;
    aht.getEvent(&hEvent, &tEvent);
    g_state.indoor_temp = tEvent.temperature;
    g_state.indoor_humi = hEvent.relative_humidity;
  }
}

// 【了解】将 Open-Meteo 返回的国际 WMO 天气数字码翻译为简短英文
const char *weatherCodeToText(int code) {
  if (code == 0) return "Clear";
  if (code <= 3) return "Cloudy";
  if (code == 45 || code == 48) return "Fog";
  if (code >= 51 && code <= 57) return "Drizzle";
  if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return "Rain";
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return "Snow";
  if (code >= 95) return "Storm";
  return "Other";
}

// ==================== 6. 网络对时与天气拉取（清单第 8 项） ====================
void syncNtpTime() {
  // 【熟练运用】东八区偏移 = 8 * 3600 秒；主备三个 NTP 服务器保障国内外都能对时成功
  configTime(NTP_GMT_OFFSET_SEC, NTP_DST_OFFSET_SEC, NTP_SERVER_1, NTP_SERVER_2, NTP_SERVER_3);
  LOG_I("NTP", "已发起网络对时请求");
}

void updateTimeString() {
  struct tm timeinfo;
  // 【掌握】第二个参数 10ms 极其关键！默认不填会阻塞长达 5000ms，填 10ms 即可保持非阻塞流畅
  if (getLocalTime(&timeinfo, LOCAL_TIME_TIMEOUT_MS)) {
    snprintf(g_state.time_str, sizeof(g_state.time_str), "%02d:%02d:%02d",
             timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
  }
}

bool fetchWeather() {
  if (WiFi.status() != WL_CONNECTED) return false;

  // 1. 先做 DNS 诊断，确认能不能解析出目标服务器 IP
  IPAddress serverIP;
  if (!WiFi.hostByName(WEATHER_API_HOST, serverIP)) {
    LOG_W("WTH", "DNS 解析失败！检查路由器外网或 DNS 设置");
    return false;
  }
  LOG_I("WTH", "DNS 解析成功，服务器 IP: %u.%u.%u.%u",
        unsigned(serverIP[0]), unsigned(serverIP[1]), unsigned(serverIP[2]), unsigned(serverIP[3]));

  // 2. 改用普通 WiFiClient 走明文 HTTP，跳过沉重的 HTTPS 握手
  WiFiClient client;
  HTTPClient http;
  char url[WEATHER_URL_BUF_LEN];
  snprintf(url, sizeof(url), WEATHER_API_URL_FMT, g_cfg.lat, g_cfg.lon);

  LOG_I("WTH", "正在拉取天气: %s", url);
  http.setConnectTimeout(HTTP_CONNECT_TIMEOUT_MS);
  http.setTimeout(HTTP_READ_TIMEOUT_MS);

  bool ok = false;
  if (http.begin(client, url)) {
    int httpCode = http.GET();
    if (httpCode == HTTP_CODE_OK) {
      String payload = http.getString();
      JsonDocument doc;
      DeserializationError err = deserializeJson(doc, payload);

      if (!err) {
        g_state.outdoor_temp = doc["current"]["temperature_2m"].as<float>();
        int wCode = doc["current"]["weather_code"].as<int>();
        snprintf(g_state.outdoor_weather, sizeof(g_state.outdoor_weather), "%s", weatherCodeToText(wCode));
        LOG_I("WTH", "更新成功 -> 室外: %.1f C, 天气: %s",
              g_state.outdoor_temp, g_state.outdoor_weather);
        ok = true;
      } else {
        LOG_W("WTH", "JSON 解析失败 (%s): %s", err_code_to_str(ERR_JSON_PARSE), err.c_str());
      }
    } else {
      LOG_W("WTH", "HTTP 失败 (%s)，状态码: %d (%s)",
            err_code_to_str(ERR_HTTP_FAIL), httpCode, http.errorToString(httpCode).c_str());
    }
    http.end();
  } else {
    LOG_W("WTH", "HTTP 初始化失败 (%s)", err_code_to_str(ERR_HTTP_FAIL));
  }
  return ok;
}

// ==================== 7. 屏幕布局渲染（128x64 四层信息流） ====================
void updateDisplay(uint32_t now) {
  char line[OLED_LINE_BUF_LEN];
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);

  // 第 1 层（顶部状态栏）：长按倒计时 > 时间 + 城市
  if (g_state.is_btn_pressed && ((uint32_t)(now - g_state.btn_press_start_ms) >= BTN_HOLD_HINT_MS)) {
    int remain = int(BTN_LONG_RESET_MS / MS_PER_SECOND) -
                 int((uint32_t)(now - g_state.btn_press_start_ms) / MS_PER_SECOND);
    if (remain < 1) remain = 1;
    snprintf(line, sizeof(line), "Reset WiFi in %ds...", remain);
  } else {
    snprintf(line, sizeof(line), "%-9s %*.*s", g_state.time_str,
             OLED_CITY_DISPLAY_LEN, OLED_CITY_DISPLAY_LEN, g_cfg.city);
  }
  display.print(line);
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  // 第 2 层（室内实测温湿度）：大字体突出显示
  display.setCursor(0, 13);
  display.print(g_cfg.is_dim_mode ? "INDOOR [DIM]" : "INDOOR");

  if (!isnan(g_state.indoor_temp) && !isnan(g_state.indoor_humi)) {
    display.setTextSize(2);
    display.setCursor(0, 23);
    snprintf(line, sizeof(line), "%.1fC %.0f%%", g_state.indoor_temp, g_state.indoor_humi);
    display.print(line);
  } else {
    display.setTextSize(1);
    display.setCursor(0, 26);
    display.print("Sensor Read Error");
  }
  display.drawLine(0, 42, 127, 42, SSD1306_WHITE);

  // 第 3 层（室外天气 API 数据）
  display.setTextSize(1);
  display.setCursor(0, 46);
  if (!isnan(g_state.outdoor_temp)) {
    snprintf(line, sizeof(line), "OUT: %.1fC %s", g_state.outdoor_temp, g_state.outdoor_weather);
    display.print(line);
  } else {
    display.print("OUT: Waiting API...");
  }

  // 第 4 层（底部网络状态）
  display.setCursor(0, 56);
  if (WiFi.status() == WL_CONNECTED) {
    display.print("IP:");
    display.print(WiFi.localIP());
  } else {
    display.print("AP:" PORTAL_AP_NAME);
  }

  display.display();
}

// ==================== 8. BOOT 键双功能：短按调亮度 / 长按重置配网 ====================
void handleBootButton(uint32_t now) {
  if (digitalRead(PIN_BTN_BOOT) == LOW) {
    if (!g_state.is_btn_pressed) {
      g_state.is_btn_pressed  = true;
      g_state.btn_press_start_ms = now;
    } else if ((uint32_t)(now - g_state.btn_press_start_ms) >= BTN_LONG_RESET_MS) {
      display.clearDisplay();
      display.setTextSize(1);
      display.setCursor(0, 22);
      display.println("WiFi Cleared!");
      display.println("Rebooting...");
      display.display();

      wm.resetSettings();
      delay(RESET_REBOOT_DELAY_MS);
      ESP.restart();
    }
  } else if (g_state.is_btn_pressed) {
    // 松手瞬间判断按压时长：介于 50ms 和 3000ms 之间视为有效“短按”
    const uint32_t duration = (uint32_t)(now - g_state.btn_press_start_ms);
    if (duration >= BTN_DEBOUNCE_MS && duration < BTN_LONG_RESET_MS) {
      g_cfg.is_dim_mode = !g_cfg.is_dim_mode;
      applyOledBrightness(g_cfg.is_dim_mode);
      const err_code_t nvs_err = saveConfig();
      if (nvs_err != ERR_OK) {
        LOG_E("BTN", "屏幕亮度已切换，但保存失败 (%s)；本次亮度仅确认在当前会话生效",
              err_code_to_str(nvs_err));
      }
      LOG_I("BTN", "短按切换屏幕亮度 -> %s", g_cfg.is_dim_mode ? "夜间低亮" : "正常高亮");
    }
    g_state.is_btn_pressed = false;
  }
}

// ==================== 9. 启动与主循环 ====================
void setup() {
  app_config_set_defaults(&g_cfg);
  app_state_init(&g_state);
  LOG_INIT(SERIAL_BAUD_RATE);
  delay(STARTUP_DELAY_MS);
  LOG_I("MAIN", "固件版本: %s", APP_FW_VERSION);

  pinMode(PIN_BTN_BOOT, INPUT_PULLUP);
  Wire.begin(PIN_I2C0_SDA, PIN_I2C0_SCL);

  // 1. 先从 NVS 恢复上次关机前的配置
  (void)loadConfig();

  // 2. 初始化 OLED 并立即应用上次保存的亮度状态
  const uint8_t oledAddr = i2cExists(OLED_I2C_ADDR_PRIMARY) ? OLED_I2C_ADDR_PRIMARY : OLED_I2C_ADDR_FALLBACK;
  LOG_I("OLED", "探测后使用 I2C 地址 0x%02X", unsigned(oledAddr));
  if (!display.begin(SSD1306_SWITCHCAPVCC, oledAddr)) {
    LOG_E("OLED", "初始化失败 (%s)", err_code_to_str(ERR_OLED_INIT));
    while (true) delay(OLED_INIT_RETRY_DELAY_MS);
  }
  applyOledBrightness(g_cfg.is_dim_mode);
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Booting DeskMonitor...");
  display.display();

  // 3. 初始化温湿度传感器并首采
  if (i2cExists(SENSOR_SHT3X_ADDR) && sht31.begin(SENSOR_SHT3X_ADDR)) {
    g_state.active_sensor = SENSOR_SHT3X;
    LOG_I("SENS", "使用 SHT3X (0x%02X)", unsigned(SENSOR_SHT3X_ADDR));
  } else if (i2cExists(SENSOR_AHTX0_ADDR) && aht.begin(&Wire)) {
    g_state.active_sensor = SENSOR_AHTX0;
    LOG_I("SENS", "使用备用 AHTX0 (0x%02X)", unsigned(SENSOR_AHTX0_ADDR));
  } else {
    LOG_W("SENS", "未初始化温湿度传感器 (%s)", err_code_to_str(ERR_SENSOR_INIT));
  }
  readSensor();

  // 4. 在手机配网页面挂载“城市/纬度/经度”自定义输入框
  paramCity = new WiFiManagerParameter(NVS_KEY_CITY, "City Name (English)", g_cfg.city, PORTAL_CITY_MAX_LEN);
  paramLat  = new WiFiManagerParameter(NVS_KEY_LAT, "Latitude (e.g. 31.23)", g_cfg.lat, PORTAL_LAT_MAX_LEN);
  paramLon  = new WiFiManagerParameter(NVS_KEY_LON, "Longitude (e.g. 121.47)", g_cfg.lon, PORTAL_LON_MAX_LEN);
  wm.addParameter(paramCity);
  wm.addParameter(paramLat);
  wm.addParameter(paramLon);
  wm.setSaveConfigCallback(onSaveParamsCallback);
  wm.setSaveParamsCallback(onSaveParamsCallback);

  WiFi.mode(WIFI_STA);
  wm.setConfigPortalBlocking(false);
  wm.setConnectTimeout(WIFI_CONNECT_TIMEOUT_S);
  wm.autoConnect(PORTAL_AP_NAME);
}

void loop() {
  wm.process();
  const uint32_t now = (uint32_t)millis();

  // 处理配网网页提交的新城市参数
  if (g_state.should_save_params) {
    g_state.should_save_params = false;
    const char *newCity = paramCity->getValue();
    const char *newLat = paramLat->getValue();
    const char *newLon = paramLon->getValue();
    if (newCity && *newCity) snprintf(g_cfg.city, sizeof(g_cfg.city), "%s", newCity);
    if (newLat && *newLat) snprintf(g_cfg.lat, sizeof(g_cfg.lat), "%s", newLat);
    if (newLon && *newLon) snprintf(g_cfg.lon, sizeof(g_cfg.lon), "%s", newLon);
    const err_code_t nvs_err = saveConfig();
    if (nvs_err != ERR_OK) {
      LOG_E("NET", "配网参数保存失败 (%s)", err_code_to_str(nvs_err));
    }
    g_state.first_fetch_done = false;
    g_state.last_weather_ms = now;
  }

  // 监测刚连上 Wi-Fi 的瞬间：先对时，2 秒后再拉取天气（给路由器 DNS 留缓冲）
  bool connected = (WiFi.status() == WL_CONNECTED);
  if (connected && !g_state.was_wifi_connected) {
    g_state.was_wifi_connected = true;
    const IPAddress ip = WiFi.localIP();
    LOG_I("NET", "已联网，IP: %u.%u.%u.%u",
          unsigned(ip[0]), unsigned(ip[1]), unsigned(ip[2]), unsigned(ip[3]));
    syncNtpTime();
    g_state.last_weather_ms = now;
    g_state.weather_ok       = false;
    g_state.first_fetch_done  = false;
  } else if (!connected) {
    g_state.was_wifi_connected = false;
  }

  handleBootButton(now);

  if ((uint32_t)(now - g_state.last_sensor_ms) >= INTERVAL_SENSOR_MS) {
    g_state.last_sensor_ms = now;
    readSensor();
  }

  // 首次联网等 2 秒；拉取成功等 10 分钟；失败则每 15 秒自动重试
  const uint32_t waitInterval = !g_state.first_fetch_done ? WEATHER_FIRST_DELAY_MS :
                                (g_state.weather_ok ? WEATHER_SUCCESS_INTERVAL_MS : WEATHER_RETRY_INTERVAL_MS);
  if (connected && ((uint32_t)(now - g_state.last_weather_ms) >= waitInterval)) {
    g_state.last_weather_ms = now;
    g_state.first_fetch_done  = true;
    g_state.weather_ok       = fetchWeather();
  }

  if ((uint32_t)(now - g_state.last_display_ms) >= INTERVAL_DISPLAY_MS) {
    g_state.last_display_ms = now;
    updateTimeString();
    updateDisplay(now);
  }
}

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

// ==================== 1. 硬件引脚与周期配置 ====================
#define I2C_SDA 4
#define I2C_SCL 5
#define BOOT_BTN_PIN 0
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

const unsigned long SENSOR_INTERVAL  = 2000;    // 室内温湿度：每 2 秒采一次
const unsigned long DISPLAY_INTERVAL = 250;     // 屏幕刷新：每 0.25 秒刷一次（保证秒表跳动平滑）
const unsigned long WEATHER_INTERVAL = 600000;  // 室外天气：每 10 分钟拉取一次（避免频繁请求被限流）
const unsigned long RESET_HOLD_MS    = 3000;    // 长按 BOOT 3 秒清除 Wi-Fi
const unsigned long DEBOUNCE_MS      = 50;      // 【掌握】按键消抖阈值：过滤小于 50ms 的机械抖动

// ==================== 2. 硬件与全局业务对象 ====================
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
Adafruit_SHT31 sht31(&Wire);
Adafruit_AHTX0 aht;
WiFiManager wm;
Preferences prefs;

// 【掌握】动态创建的自定义配网输入项（必须用全局指针，防止 setup 结束后内存销毁导致崩溃）
WiFiManagerParameter* paramCity = nullptr;
WiFiManagerParameter* paramLat  = nullptr;
WiFiManagerParameter* paramLon  = nullptr;

enum SensorType { NONE, SENSOR_SHT3X, SENSOR_AHTX0 };
SensorType activeSensor = NONE;

// ==================== 3. 持久化配置与运行状态 ====================
// 用户可配置项（从 NVS 闪存读取，默认上海坐标）
String cfgCity = "Shanghai";
String cfgLat  = "31.23";
String cfgLon  = "121.47";
bool isDimMode = false;        // 屏幕夜间低亮开关

// 实时业务数据
float indoorTemp  = NAN;
float indoorHumi  = NAN;
float outdoorTemp = NAN;
String outdoorWeather = "--";
String timeStr        = "--:--:--";

// 任务时间戳与状态标志
unsigned long lastSensorTime  = 0;
unsigned long lastDisplayTime = 0;
unsigned long lastWeatherTime = 0;
bool wasWifiConnected         = false;
bool weatherOk      = false;
bool firstFetchDone = false;
bool shouldSaveParams         = false;

bool isBtnPressed          = false;
unsigned long btnPressStart = 0;

// ==================== 4. NVS 掉电存储模块（清单第 7 项） ====================
void loadConfig() {
  // 参数 1 是命名空间（类似文件夹名），参数 2 为 true 表示只读模式
  prefs.begin("deskmon", true);
  cfgCity   = prefs.getString("city", "Shanghai");
  cfgLat    = prefs.getString("lat", "31.23");
  cfgLon    = prefs.getString("lon", "121.47");
  isDimMode = prefs.getBool("dim", false);
  prefs.end();

  Serial.printf("[NVS] 已加载配置 -> 城市:%s (%s,%s) | 低亮模式:%s\n",
                cfgCity.c_str(), cfgLat.c_str(), cfgLon.c_str(),
                isDimMode ? "开" : "关");
}

void saveConfig() {
  // 参数 2 为 false 表示读写模式；仅在配置真正变化时调用，保护闪存寿命
  prefs.begin("deskmon", false);
  prefs.putString("city", cfgCity);
  prefs.putString("lat", cfgLat);
  prefs.putString("lon", cfgLon);
  prefs.putBool("dim", isDimMode);
  prefs.end();
  Serial.println("[NVS] 配置已写入闪存");
}

// WiFiManager 保存参数时的回调函数（只置标志位，不在回调里做耗时操作）
void onSaveParamsCallback() {
  shouldSaveParams = true;
}

// ==================== 5. 硬件采集与天气码翻译 ====================
bool i2cExists(uint8_t addr) {
  Wire.beginTransmission(addr);
  return (Wire.endTransmission() == 0);
}

void readSensor() {
  if (activeSensor == SENSOR_SHT3X) {
    indoorTemp = sht31.readTemperature();
    indoorHumi = sht31.readHumidity();
  } else if (activeSensor == SENSOR_AHTX0) {
    sensors_event_t hEvent, tEvent;
    aht.getEvent(&hEvent, &tEvent);
    indoorTemp = tEvent.temperature;
    indoorHumi = hEvent.relative_humidity;
  }
}

// 【了解】将 Open-Meteo 返回的国际 WMO 天气数字码翻译为简短英文
String weatherCodeToText(int code) {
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
  configTime(8 * 3600, 0, "ntp.aliyun.com", "pool.ntp.org", "time.nist.gov");
  Serial.println("[NTP] 已发起网络对时请求");
}

void updateTimeString() {
  struct tm timeinfo;
  // 【掌握】第二个参数 10ms 极其关键！默认不填会阻塞长达 5000ms，填 10ms 即可保持非阻塞流畅
  if (getLocalTime(&timeinfo, 10)) {
    char buf[12];
    snprintf(buf, sizeof(buf), "%02d:%02d:%02d",
             timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
    timeStr = String(buf);
  }
}

bool fetchWeather() {
  if (WiFi.status() != WL_CONNECTED) return false;

  // 1. 先做 DNS 诊断，确认能不能解析出目标服务器 IP
  IPAddress serverIP;
  if (!WiFi.hostByName("api.open-meteo.com", serverIP)) {
    Serial.println("[API] DNS 解析失败！检查路由器外网或 DNS 设置");
    return false;
  }
  Serial.print("[API] DNS 解析成功，服务器 IP: ");
  Serial.println(serverIP);

  // 2. 改用普通 WiFiClient 走明文 HTTP，跳过沉重的 HTTPS 握手
  WiFiClient client;
  HTTPClient http;
  String url = "http://api.open-meteo.com/v1/forecast?latitude=" + cfgLat +
               "&longitude=" + cfgLon + "&current=temperature_2m,weather_code";

  Serial.println("[API] 正在拉取天气: " + url);
  http.setConnectTimeout(10000); // 连接超时放宽到 10 秒
  http.setTimeout(10000);        // 读取超时放宽到 10 秒

  bool ok = false;
  if (http.begin(client, url)) {
    int httpCode = http.GET();
    if (httpCode == HTTP_CODE_OK) {
      String payload = http.getString();
      JsonDocument doc;
      DeserializationError err = deserializeJson(doc, payload);

      if (!err) {
        outdoorTemp    = doc["current"]["temperature_2m"].as<float>();
        int wCode      = doc["current"]["weather_code"].as<int>();
        outdoorWeather = weatherCodeToText(wCode);
        Serial.printf("[API] 更新成功 -> 室外: %.1f C, 天气: %s\n",
                      outdoorTemp, outdoorWeather.c_str());
        ok = true;
      } else {
        Serial.printf("[API] JSON 解析失败: %s\n", err.c_str());
      }
    } else {
      Serial.printf("[API] HTTP 失败，状态码: %d (%s)\n",
                    httpCode, http.errorToString(httpCode).c_str());
    }
    http.end();
  }
  return ok;
}

// ==================== 7. 屏幕布局渲染（128x64 四层信息流） ====================
void updateDisplay(unsigned long now) {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);

  // 第 1 层（顶部状态栏）：长按倒计时 > 时间 + 城市
  if (isBtnPressed && (now - btnPressStart >= 400)) {
    int remain = 3 - (int)((now - btnPressStart) / 1000);
    if (remain < 1) remain = 1;
    display.printf("Reset WiFi in %ds...", remain);
  } else {
    display.printf("%-9s %10s", timeStr.c_str(), cfgCity.substring(0, 10).c_str());
  }
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  // 第 2 层（室内实测温湿度）：大字体突出显示
  display.setCursor(0, 13);
  display.print(isDimMode ? "INDOOR [DIM]" : "INDOOR");

  if (!isnan(indoorTemp) && !isnan(indoorHumi)) {
    display.setTextSize(2);
    display.setCursor(0, 23);
    display.printf("%.1fC %.0f%%", indoorTemp, indoorHumi);
  } else {
    display.setTextSize(1);
    display.setCursor(0, 26);
    display.print("Sensor Read Error");
  }
  display.drawLine(0, 42, 127, 42, SSD1306_WHITE);

  // 第 3 层（室外天气 API 数据）
  display.setTextSize(1);
  display.setCursor(0, 46);
  if (!isnan(outdoorTemp)) {
    display.printf("OUT: %.1fC %s", outdoorTemp, outdoorWeather.c_str());
  } else {
    display.print("OUT: Waiting API...");
  }

  // 第 4 层（底部网络状态）
  display.setCursor(0, 56);
  if (WiFi.status() == WL_CONNECTED) {
    display.print("IP:");
    display.print(WiFi.localIP());
  } else {
    display.print("AP:DeskMonitor-Setup");
  }

  display.display();
}

// ==================== 8. BOOT 键双功能：短按调亮度 / 长按重置配网 ====================
void handleBootButton(unsigned long now) {
  if (digitalRead(BOOT_BTN_PIN) == LOW) {
    if (!isBtnPressed) {
      isBtnPressed  = true;
      btnPressStart = now;
    } else if (now - btnPressStart >= RESET_HOLD_MS) {
      display.clearDisplay();
      display.setTextSize(1);
      display.setCursor(0, 22);
      display.println("WiFi Cleared!");
      display.println("Rebooting...");
      display.display();

      wm.resetSettings();
      delay(1200);
      ESP.restart();
    }
  } else if (isBtnPressed) {
    // 松手瞬间判断按压时长：介于 50ms 和 3000ms 之间视为有效“短按”
    unsigned long duration = now - btnPressStart;
    if (duration >= DEBOUNCE_MS && duration < RESET_HOLD_MS) {
      isDimMode = !isDimMode;
      display.dim(isDimMode);  // 硬件级降低 OLED 对比度，省电防烧屏
      saveConfig();            // 立刻存入 NVS，断电重启依然生效
      Serial.printf("[BTN] 短按切换屏幕亮度 -> %s\n", isDimMode ? "夜间低亮" : "正常高亮");
    }
    isBtnPressed = false;
  }
}

// ==================== 9. 启动与主循环 ====================
void setup() {
  Serial.begin(115200);
  delay(800);

  pinMode(BOOT_BTN_PIN, INPUT_PULLUP);
  Wire.begin(I2C_SDA, I2C_SCL);

  // 1. 先从 NVS 恢复上次关机前的配置
  loadConfig();

  // 2. 初始化 OLED 并立即应用上次保存的亮度状态
  uint8_t oledAddr = i2cExists(0x3C) ? 0x3C : 0x3D;
  if (!display.begin(SSD1306_SWITCHCAPVCC, oledAddr)) {
    Serial.println("OLED 初始化失败");
    while (true) delay(1000);
  }
  display.dim(isDimMode);
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Booting DeskMonitor...");
  display.display();

  // 3. 初始化温湿度传感器并首采
  if (i2cExists(0x44) && sht31.begin(0x44)) {
    activeSensor = SENSOR_SHT3X;
  } else if (i2cExists(0x38) && aht.begin(&Wire)) {
    activeSensor = SENSOR_AHTX0;
  }
  readSensor();

  // 4. 在手机配网页面挂载“城市/纬度/经度”自定义输入框
  paramCity = new WiFiManagerParameter("city", "City Name (English)", cfgCity.c_str(), 15);
  paramLat  = new WiFiManagerParameter("lat", "Latitude (e.g. 31.23)", cfgLat.c_str(), 12);
  paramLon  = new WiFiManagerParameter("lon", "Longitude (e.g. 121.47)", cfgLon.c_str(), 12);
  wm.addParameter(paramCity);
  wm.addParameter(paramLat);
  wm.addParameter(paramLon);
  wm.setSaveConfigCallback(onSaveParamsCallback);
  wm.setSaveParamsCallback(onSaveParamsCallback);

  WiFi.mode(WIFI_STA);
  wm.setConfigPortalBlocking(false);
  wm.setConnectTimeout(10);
  wm.autoConnect("DeskMonitor-Setup");
}

void loop() {
  wm.process();
  unsigned long now = millis();

  // 处理配网网页提交的新城市参数
  if (shouldSaveParams) {
    shouldSaveParams = false;
    String newCity = String(paramCity->getValue());
    String newLat  = String(paramLat->getValue());
    String newLon  = String(paramLon->getValue());
    if (newCity.length() > 0) cfgCity = newCity;
    if (newLat.length() > 0)  cfgLat  = newLat;
    if (newLon.length() > 0)  cfgLon  = newLon;
    saveConfig();
   firstFetchDone = false;
   lastWeatherTime = now;
  }

  // 监测网络从“未连上”变为“刚连上”的瞬间：立刻对时并拉取天气
  // 监测刚连上 Wi-Fi 的瞬间：先对时，2 秒后再拉取天气（给路由器 DNS 留缓冲）
  bool connected = (WiFi.status() == WL_CONNECTED);
  if (connected && !wasWifiConnected) {
    wasWifiConnected = true;
    Serial.print("[WiFi] 已联网，IP: ");
    Serial.println(WiFi.localIP());
    syncNtpTime();
    lastWeatherTime = now;
    weatherOk       = false;
    firstFetchDone  = false;
  } else if (!connected) {
    wasWifiConnected = false;
  }

  handleBootButton(now);

  if (now - lastSensorTime >= SENSOR_INTERVAL) {
    lastSensorTime = now;
    readSensor();
  }

  // 首次联网等 2 秒；拉取成功等 10 分钟；失败则每 15 秒自动重试
  unsigned long waitInterval = !firstFetchDone ? 2000 : (weatherOk ? WEATHER_INTERVAL : 15000);
  if (connected && (now - lastWeatherTime >= waitInterval)) {
    lastWeatherTime = now;
    firstFetchDone  = true;
    weatherOk       = fetchWeather();
  }

  if (now - lastDisplayTime >= DISPLAY_INTERVAL) {
    lastDisplayTime = now;
    updateTimeString();
    updateDisplay(now);
  }
}
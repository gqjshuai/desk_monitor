#include "cloud_sync.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <math.h>
#include <string.h>
#include <time.h>
#include "config.h"
#include "logger.h"

static_assert(WEATHER_URL_BUF_LEN >= sizeof(WEATHER_API_URL_FMT) + 2 * (CFG_COORD_BUF_LEN - 1) - 4,
              "Weather URL buffer too small");

static const char *weatherCodeToText(int code) {
  if (code == 0) return "Clear";
  if (code <= 3) return "Cloudy";
  if (code == 45 || code == 48) return "Fog";
  if (code >= 51 && code <= 57) return "Drizzle";
  if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return "Rain";
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return "Snow";
  if (code >= 95) return "Storm";
  return "Other";
}

void cloud_sync_start_ntp(void) {
  // 【熟练运用】东八区偏移 = 8 * 3600 秒；主备三个 NTP 服务器保障国内外都能对时成功
  configTime(NTP_GMT_OFFSET_SEC, NTP_DST_OFFSET_SEC, NTP_SERVER_1, NTP_SERVER_2, NTP_SERVER_3);
  LOG_I("NTP", "已发起网络对时请求");
}

bool cloud_sync_get_time_str(char *out_buf, size_t buf_len) {
  if (out_buf == nullptr || buf_len < sizeof("HH:MM:SS")) {
    return false;
  }
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, LOCAL_TIME_TIMEOUT_MS)) {
    return false;
  }
  snprintf(out_buf, buf_len, "%02d:%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
  return true;
}

err_code_t cloud_sync_fetch_weather(const app_config_t *cfg, float *out_temp_c,
                                    char *out_weather_text, size_t text_buf_len) {
  if (cfg == nullptr || out_temp_c == nullptr || out_weather_text == nullptr || text_buf_len == 0) {
    return ERR_INVALID_ARG;
  }
  if (WiFi.status() != WL_CONNECTED) {
    return ERR_WIFI_DISCONNECTED;
  }

  // 1. 先做 DNS 诊断，确认能不能解析出目标服务器 IP
  IPAddress serverIP;
  if (!WiFi.hostByName(WEATHER_API_HOST, serverIP)) {
    LOG_W("WTH", "DNS 解析失败！检查路由器外网或 DNS 设置");
    return ERR_HTTP_FAIL;
  }
  LOG_I("WTH", "DNS 解析成功，服务器 IP: %u.%u.%u.%u",
        unsigned(serverIP[0]), unsigned(serverIP[1]), unsigned(serverIP[2]), unsigned(serverIP[3]));

  // 2. 改用普通 WiFiClient 走明文 HTTP，跳过沉重的 HTTPS 握手
  WiFiClient client;
  HTTPClient http;
  char url[WEATHER_URL_BUF_LEN];
  snprintf(url, sizeof(url), WEATHER_API_URL_FMT, cfg->lat, cfg->lon);

  LOG_I("WTH", "正在拉取天气: %s", url);
  http.setConnectTimeout(HTTP_CONNECT_TIMEOUT_MS);
  http.setTimeout(HTTP_READ_TIMEOUT_MS);

  if (!http.begin(client, url)) {
    LOG_W("WTH", "HTTP 初始化失败 (%s)", err_code_to_str(ERR_HTTP_FAIL));
    return ERR_HTTP_FAIL;
  }

  http.useHTTP10(true);
  const int httpCode = http.GET();
  if (httpCode != HTTP_CODE_OK) {
    LOG_W("WTH", "HTTP 失败 (%s)，状态码: %d (%s)",
          err_code_to_str(ERR_HTTP_FAIL), httpCode, http.errorToString(httpCode).c_str());
    http.end();
    return ERR_HTTP_FAIL;
  }

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) {
    LOG_W("WTH", "JSON 解析失败 (%s): %s", err_code_to_str(ERR_JSON_PARSE), err.c_str());
    return ERR_JSON_PARSE;
  }

  const JsonVariantConst temp = doc["current"]["temperature_2m"];
  const JsonVariantConst code = doc["current"]["weather_code"];
  if (!temp.is<float>() || !isfinite(temp.as<float>()) || !code.is<int>()) {
    LOG_W("WTH", "JSON 解析失败 (%s): current 字段无效", err_code_to_str(ERR_JSON_PARSE));
    return ERR_JSON_PARSE;
  }
  const char *weather_text = weatherCodeToText(code.as<int>());
  if (strlen(weather_text) >= text_buf_len) {
    return ERR_INVALID_ARG;
  }
  snprintf(out_weather_text, text_buf_len, "%s", weather_text);
  *out_temp_c = temp.as<float>();
  LOG_I("WTH", "更新成功 -> 室外: %.1f C, 天气: %s", *out_temp_c, out_weather_text);
  return ERR_OK;
}

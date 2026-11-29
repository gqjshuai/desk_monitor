#include "app_controller.h"

#include <Arduino.h>
#include "app_state.h"
#include "config.h"
#include "logger.h"
#include "drivers/button_driver.h"
#include "drivers/env_sensor.h"
#include "drivers/i2c_bus.h"
#include "drivers/oled_driver.h"
#include "services/cloud_sync.h"
#include "services/net_portal.h"
#include "services/nvs_store.h"
#include "ui_view.h"

static app_config_t g_cfg;
static app_state_t g_state;
static constexpr size_t kIpBufLen = sizeof("255.255.255.255");

static void handleBootButton(uint32_t now) {
  btn_snapshot_t snap{};
  const btn_event_t event = button_driver_poll(now, &snap);
  g_state.is_btn_pressed = snap.is_pressed;
  g_state.btn_hold_ms = snap.hold_ms;

  if (event == BTN_EVT_LONG_PRESS) {
    ui_view_show_wifi_cleared();
    net_portal_reset_credentials();
    delay(RESET_REBOOT_DELAY_MS);
    ESP.restart();
  } else if (event == BTN_EVT_SHORT_CLICK) {
    g_cfg.is_dim_mode = !g_cfg.is_dim_mode;
    oled_driver_set_dim(g_cfg.is_dim_mode);
    const err_code_t nvs_err = nvs_store_save(&g_cfg);
    if (nvs_err != ERR_OK) {
      LOG_E("BTN", "屏幕亮度已切换，但保存失败 (%s)；本次亮度仅确认在当前会话生效",
            err_code_to_str(nvs_err));
    }
    LOG_I("BTN", "短按切换屏幕亮度 -> %s", g_cfg.is_dim_mode ? "夜间低亮" : "正常高亮");
  }
}

// ==================== 9. 启动与主循环 ====================
void app_init(void) {
  app_config_set_defaults(&g_cfg);
  app_state_init(&g_state);
  LOG_INIT(SERIAL_BAUD_RATE);
  delay(STARTUP_DELAY_MS);
  LOG_I("MAIN", "固件版本: %s", APP_FW_VERSION);

  button_driver_init();
  const err_code_t bus_err = i2c_bus_init();
  if (bus_err != ERR_OK) {
    LOG_E("I2C", "启动时总线初始化失败 (%s)", err_code_to_str(bus_err));
  }

  // 1. 先从 NVS 恢复上次关机前的配置
  (void)nvs_store_load(&g_cfg);

  // 2. 初始化 OLED 并立即应用上次保存的亮度状态
  uint8_t oledAddr = 0;
  if (oled_driver_init(g_cfg.is_dim_mode, &oledAddr) != ERR_OK) {
    while (true) delay(OLED_INIT_RETRY_DELAY_MS);
  }
  ui_view_show_boot();

  // 3. 初始化温湿度传感器并首采
  (void)env_sensor_init(&g_state.active_sensor);
  (void)env_sensor_read(&g_state.indoor_temp, &g_state.indoor_humi);

  (void)net_portal_init(&g_cfg);
}

void app_loop(void) {
  net_portal_process();
  const uint32_t now = (uint32_t)millis();

  // 处理配网网页提交的新城市参数
  if (net_portal_consume_saved_params(&g_cfg)) {
    const err_code_t nvs_err = nvs_store_save(&g_cfg);
    if (nvs_err != ERR_OK) {
      LOG_E("NET", "配网参数保存失败 (%s)", err_code_to_str(nvs_err));
    }
    g_state.first_fetch_done = false;
    g_state.last_weather_ms = now;
  }

  // 监测刚连上 Wi-Fi 的瞬间：先对时，2 秒后再拉取天气（给路由器 DNS 留缓冲）
  const bool connected = net_portal_is_connected();
  if (connected && !g_state.was_wifi_connected) {
    g_state.was_wifi_connected = true;
    char ip[kIpBufLen];
    (void)net_portal_get_ip_str(ip, sizeof(ip));
    LOG_I("NET", "已联网，IP: %s", ip);
    cloud_sync_start_ntp();
    g_state.last_weather_ms = now;
    g_state.weather_ok       = false;
    g_state.first_fetch_done  = false;
  } else if (!connected) {
    g_state.was_wifi_connected = false;
  }

  handleBootButton(now);

  if ((uint32_t)(now - g_state.last_sensor_ms) >= INTERVAL_SENSOR_MS) {
    g_state.last_sensor_ms = now;
    (void)env_sensor_read(&g_state.indoor_temp, &g_state.indoor_humi);
  }

  // 首次联网等 2 秒；拉取成功等 10 分钟；失败则每 15 秒自动重试
  const uint32_t waitInterval = !g_state.first_fetch_done ? WEATHER_FIRST_DELAY_MS :
                                (g_state.weather_ok ? WEATHER_SUCCESS_INTERVAL_MS : WEATHER_RETRY_INTERVAL_MS);
  if (connected && ((uint32_t)(now - g_state.last_weather_ms) >= waitInterval)) {
    g_state.last_weather_ms = now;
    g_state.first_fetch_done  = true;
    g_state.weather_ok = cloud_sync_fetch_weather(&g_cfg, &g_state.outdoor_temp,
                                                  g_state.outdoor_weather, sizeof(g_state.outdoor_weather)) == ERR_OK;
  }

  if ((uint32_t)(now - g_state.last_display_ms) >= INTERVAL_DISPLAY_MS) {
    g_state.last_display_ms = now;
    (void)cloud_sync_get_time_str(g_state.time_str, sizeof(g_state.time_str));
    char ip[kIpBufLen];
    const bool wifi_connected = net_portal_get_ip_str(ip, sizeof(ip));
    ui_view_render_dashboard(&g_cfg, &g_state, wifi_connected, ip);
  }
}

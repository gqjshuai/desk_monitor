#include "ui_view.h"

#include <math.h>
#include <stdio.h>
#include "config.h"
#include "drivers/oled_driver.h"

namespace {
constexpr int16_t kLeftX = 0;
constexpr int16_t kTopY = 0;
constexpr int16_t kTopDividerY = 10;
constexpr int16_t kIndoorLabelY = 13;
constexpr int16_t kIndoorValueY = 23;
constexpr int16_t kIndoorErrorY = 26;
constexpr int16_t kIndoorDividerY = 42;
constexpr int16_t kOutdoorY = 46;
constexpr int16_t kNetworkY = 56;
constexpr int16_t kResetMessageY = 22;
constexpr uint8_t kRegularTextSize = 1;
constexpr uint8_t kLargeTextSize = 2;
}

void ui_view_show_boot(void) {
  oled_driver_draw_text(kLeftX, kTopY, kRegularTextSize, "Booting DeskMonitor...\r\n");
  oled_driver_flush();
}

void ui_view_show_wifi_cleared(void) {
  oled_driver_clear();
  oled_driver_draw_text(kLeftX, kResetMessageY, kRegularTextSize, "WiFi Cleared!\r\nRebooting...\r\n");
  oled_driver_flush();
}

void ui_view_render_dashboard(const app_config_t *cfg, const app_state_t *state,
                              bool wifi_connected, const char *ip_str) {
  if (cfg == nullptr || state == nullptr) {
    return;
  }
  char line[OLED_LINE_BUF_LEN];
  oled_driver_clear();

  // 第 1 层（顶部状态栏）：长按倒计时 > 时间 + 城市
  if (state->is_btn_pressed && state->btn_hold_ms >= BTN_HOLD_HINT_MS) {
    int remain = int(BTN_LONG_RESET_MS / MS_PER_SECOND) -
                 int(state->btn_hold_ms / MS_PER_SECOND);
    if (remain < 1) remain = 1;
    snprintf(line, sizeof(line), "Reset WiFi in %ds...", remain);
  } else {
    snprintf(line, sizeof(line), "%-9s %*.*s", state->time_str,
             OLED_CITY_DISPLAY_LEN, OLED_CITY_DISPLAY_LEN, cfg->city);
  }
  oled_driver_draw_text(kLeftX, kTopY, kRegularTextSize, line);
  oled_driver_draw_hline(kLeftX, kTopDividerY, OLED_WIDTH);

  // 第 2 层（室内实测温湿度）：大字体突出显示
  oled_driver_draw_text(kLeftX, kIndoorLabelY, kRegularTextSize,
                        cfg->is_dim_mode ? "INDOOR [DIM]" : "INDOOR");

  if (!isnan(state->indoor_temp) && !isnan(state->indoor_humi)) {
    snprintf(line, sizeof(line), "%.1fC %.0f%%", state->indoor_temp, state->indoor_humi);
    oled_driver_draw_text(kLeftX, kIndoorValueY, kLargeTextSize, line);
  } else {
    oled_driver_draw_text(kLeftX, kIndoorErrorY, kRegularTextSize, "Sensor Read Error");
  }
  oled_driver_draw_hline(kLeftX, kIndoorDividerY, OLED_WIDTH);

  // 第 3 层（室外天气 API 数据）
  if (!isnan(state->outdoor_temp)) {
    snprintf(line, sizeof(line), "OUT: %.1fC %s", state->outdoor_temp, state->outdoor_weather);
    oled_driver_draw_text(kLeftX, kOutdoorY, kRegularTextSize, line);
  } else {
    oled_driver_draw_text(kLeftX, kOutdoorY, kRegularTextSize, "OUT: Waiting API...");
  }

  // 第 4 层（底部网络状态）
  if (wifi_connected && ip_str != nullptr && ip_str[0] != '\0') {
    snprintf(line, sizeof(line), "IP:%s", ip_str);
    oled_driver_draw_text(kLeftX, kNetworkY, kRegularTextSize, line);
  } else {
    oled_driver_draw_text(kLeftX, kNetworkY, kRegularTextSize, "AP:" PORTAL_AP_NAME);
  }

  oled_driver_flush();
}

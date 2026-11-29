#include "oled_driver.h"

#include <Adafruit_SSD1306.h>
#include <Wire.h>
#include "config.h"
#include "i2c_bus.h"
#include "logger.h"

static Adafruit_SSD1306 s_display(OLED_WIDTH, OLED_HEIGHT, &Wire, OLED_RST_PIN);
static bool s_initialized = false;

err_code_t oled_driver_init(bool initial_dim, uint8_t *out_addr) {
  const uint8_t addr = i2c_bus_probe(OLED_I2C_ADDR_PRIMARY) ? OLED_I2C_ADDR_PRIMARY : OLED_I2C_ADDR_FALLBACK;
  LOG_I("OLED", "探测后使用 I2C 地址 0x%02X", unsigned(addr));
  s_initialized = s_display.begin(SSD1306_SWITCHCAPVCC, addr, /*reset=*/true, /*periphBegin=*/false);
  if (!s_initialized) {
    LOG_E("OLED", "初始化失败 (%s)", err_code_to_str(ERR_OLED_INIT));
    return ERR_OLED_INIT;
  }

  oled_driver_set_dim(initial_dim);
  oled_driver_clear();
  s_display.setTextColor(SSD1306_WHITE);
  if (out_addr != nullptr) {
    *out_addr = addr;
  }
  return ERR_OK;
}

void oled_driver_set_dim(bool dim_mode) {
  if (!s_initialized) {
    return;
  }
  const uint8_t contrast = dim_mode ? OLED_CONTRAST_DIM : OLED_CONTRAST_NORMAL;
  s_display.ssd1306_command(SSD1306_SETCONTRAST);
  s_display.ssd1306_command(contrast);
  LOG_D("OLED", "Contrast: 0x%02X", unsigned(contrast));
}

void oled_driver_clear(void) {
  if (s_initialized) {
    s_display.clearDisplay();
  }
}

void oled_driver_draw_text(int16_t x, int16_t y, uint8_t text_size, const char *text) {
  if (!s_initialized || text == nullptr) {
    return;
  }
  s_display.setTextSize(text_size);
  s_display.setCursor(x, y);
  s_display.print(text);
}

void oled_driver_draw_hline(int16_t x, int16_t y, int16_t w) {
  if (s_initialized) {
    s_display.drawFastHLine(x, y, w, SSD1306_WHITE);
  }
}

void oled_driver_flush(void) {
  if (s_initialized) {
    s_display.display();
  }
}

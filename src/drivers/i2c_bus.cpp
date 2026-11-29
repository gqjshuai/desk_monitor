#include "i2c_bus.h"

#include <Wire.h>
#include "config.h"
#include "logger.h"

static bool s_initialized = false;
static bool s_init_attempted = false;

err_code_t i2c_bus_init(void) {
  if (!s_init_attempted) {
    s_init_attempted = true;
    s_initialized = Wire.begin(PIN_I2C0_SDA, PIN_I2C0_SCL);
    if (!s_initialized) {
      LOG_E("I2C", "总线初始化失败 (%s)", err_code_to_str(ERR_I2C_BUS));
    }
  }
  return s_initialized ? ERR_OK : ERR_I2C_BUS;
}

bool i2c_bus_probe(uint8_t addr) {
  if (!s_initialized) {
    return false;
  }
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

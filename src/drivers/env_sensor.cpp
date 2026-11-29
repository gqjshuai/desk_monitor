#include "env_sensor.h"

#include <Adafruit_AHTX0.h>
#include <Adafruit_SHT31.h>
#include <Wire.h>
#include "config.h"
#include "i2c_bus.h"
#include "logger.h"

static Adafruit_SHT31 s_sht31(&Wire);
static Adafruit_AHTX0 s_aht;
static sensor_type_t s_active_sensor = SENSOR_NONE;

err_code_t env_sensor_init(sensor_type_t *out_type) {
  s_active_sensor = SENSOR_NONE;
  if (i2c_bus_probe(SENSOR_SHT3X_ADDR) && s_sht31.begin(SENSOR_SHT3X_ADDR)) {
    s_active_sensor = SENSOR_SHT3X;
    LOG_I("SENS", "使用 SHT3X (0x%02X)", unsigned(SENSOR_SHT3X_ADDR));
  } else if (i2c_bus_probe(SENSOR_AHTX0_ADDR) && s_aht.begin(&Wire)) {
    s_active_sensor = SENSOR_AHTX0;
    LOG_I("SENS", "使用备用 AHTX0 (0x%02X)", unsigned(SENSOR_AHTX0_ADDR));
  } else {
    LOG_W("SENS", "未初始化温湿度传感器 (%s)", err_code_to_str(ERR_SENSOR_INIT));
  }

  if (out_type != nullptr) {
    *out_type = s_active_sensor;
  }
  return s_active_sensor == SENSOR_NONE ? ERR_SENSOR_INIT : ERR_OK;
}

err_code_t env_sensor_read(float *out_temp_c, float *out_humi_pct) {
  if (out_temp_c == nullptr || out_humi_pct == nullptr) {
    return ERR_INVALID_ARG;
  }

  *out_temp_c = NAN;
  *out_humi_pct = NAN;

  float temp = NAN;
  float humi = NAN;
  switch (s_active_sensor) {
    case SENSOR_SHT3X:
      temp = s_sht31.readTemperature();
      humi = s_sht31.readHumidity();
      break;
    case SENSOR_AHTX0: {
      sensors_event_t hEvent{}, tEvent{};
      if (s_aht.getEvent(&hEvent, &tEvent)) {
        temp = tEvent.temperature;
        humi = hEvent.relative_humidity;
      }
      break;
    }
    default:
      return ERR_SENSOR_INIT;
  }

  if (isnan(temp) || isnan(humi)) {
    LOG_W("SENS", "温湿度读取失败 (%s)", err_code_to_str(ERR_SENSOR_READ));
    return ERR_SENSOR_READ;
  }
  *out_temp_c = temp;
  *out_humi_pct = humi;
  return ERR_OK;
}

sensor_type_t env_sensor_get_type(void) {
  return s_active_sensor;
}

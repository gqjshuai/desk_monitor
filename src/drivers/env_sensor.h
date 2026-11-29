#pragma once

#include "app_state.h"
#include "err_codes.h"

err_code_t env_sensor_init(sensor_type_t *out_type);
err_code_t env_sensor_read(float *out_temp_c, float *out_humi_pct);
sensor_type_t env_sensor_get_type(void);

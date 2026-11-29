#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "app_state.h"
#include "err_codes.h"

void cloud_sync_start_ntp(void);
bool cloud_sync_get_time_str(char *out_buf, size_t buf_len);
err_code_t cloud_sync_fetch_weather(const app_config_t *cfg, float *out_temp_c,
                                    char *out_weather_text, size_t text_buf_len);

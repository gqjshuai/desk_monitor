#pragma once

#include "app_state.h"
#include "err_codes.h"

err_code_t nvs_store_load(app_config_t *cfg);
err_code_t nvs_store_save(const app_config_t *cfg);

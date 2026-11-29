#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "app_state.h"
#include "err_codes.h"

err_code_t net_portal_init(const app_config_t *cfg);
void net_portal_process(void);
bool net_portal_consume_saved_params(app_config_t *cfg);
bool net_portal_is_connected(void);
bool net_portal_get_ip_str(char *out_buf, size_t buf_len);
void net_portal_reset_credentials(void);

#pragma once

#include <stdbool.h>
#include "app_state.h"

void ui_view_show_boot(void);
void ui_view_show_wifi_cleared(void);
void ui_view_render_dashboard(const app_config_t *cfg, const app_state_t *state,
                              bool wifi_connected, const char *ip_str);

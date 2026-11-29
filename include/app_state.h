#pragma once

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "config.h"

typedef enum {
    SENSOR_NONE = 0,
    SENSOR_SHT3X,
    SENSOR_AHTX0
} sensor_type_t;

typedef struct {
    char city[CFG_CITY_BUF_LEN];
    char lat[CFG_COORD_BUF_LEN];
    char lon[CFG_COORD_BUF_LEN];
    bool is_dim_mode;
} app_config_t;

typedef struct {
    sensor_type_t active_sensor;
    float indoor_temp;
    float indoor_humi;
    float outdoor_temp;
    char outdoor_weather[WEATHER_TEXT_BUF_LEN];
    char time_str[TIME_STR_BUF_LEN];

    uint32_t last_sensor_ms;
    uint32_t last_display_ms;
    uint32_t last_weather_ms;

    bool was_wifi_connected;
    bool weather_ok;
    bool first_fetch_done;
    bool should_save_params;

    bool is_btn_pressed;
    uint32_t btn_press_start_ms;
} app_state_t;

static inline void app_config_set_defaults(app_config_t *cfg) {
    if (!cfg) {
        return;
    }
    snprintf(cfg->city, sizeof(cfg->city), "%s", DEFAULT_CITY);
    snprintf(cfg->lat, sizeof(cfg->lat), "%s", DEFAULT_LAT);
    snprintf(cfg->lon, sizeof(cfg->lon), "%s", DEFAULT_LON);
    cfg->is_dim_mode = DEFAULT_DIM_MODE;
}

static inline void app_state_init(app_state_t *state) {
    if (!state) {
        return;
    }
    state->active_sensor = SENSOR_NONE;
    state->indoor_temp = NAN;
    state->indoor_humi = NAN;
    state->outdoor_temp = NAN;
    snprintf(state->outdoor_weather, sizeof(state->outdoor_weather), "%s", "--");
    snprintf(state->time_str, sizeof(state->time_str), "%s", "--:--:--");

    state->last_sensor_ms = 0;
    state->last_display_ms = 0;
    state->last_weather_ms = 0;

    state->was_wifi_connected = false;
    state->weather_ok = false;
    state->first_fetch_done = false;
    state->should_save_params = false;

    state->is_btn_pressed = false;
    state->btn_press_start_ms = 0;
}

#pragma once

#include <stdint.h>

typedef enum {
    ERR_OK = 0,
    ERR_FAIL = -1,
    ERR_INVALID_ARG = -2,
    ERR_TIMEOUT = -3,
    ERR_NOT_FOUND = -4,
    ERR_I2C_BUS = -5,
    ERR_OLED_INIT = -6,
    ERR_SENSOR_INIT = -7,
    ERR_SENSOR_READ = -8,
    ERR_NVS_OPEN = -9,
    ERR_NVS_IO = -10,
    ERR_WIFI_DISCONNECTED = -11,
    ERR_HTTP_FAIL = -12,
    ERR_JSON_PARSE = -13
} err_code_t;

static inline const char *err_code_to_str(err_code_t code) {
    switch (code) {
        case ERR_OK:                return "OK";
        case ERR_FAIL:              return "FAIL";
        case ERR_INVALID_ARG:       return "INVALID_ARG";
        case ERR_TIMEOUT:           return "TIMEOUT";
        case ERR_NOT_FOUND:         return "NOT_FOUND";
        case ERR_I2C_BUS:           return "I2C_BUS";
        case ERR_OLED_INIT:         return "OLED_INIT";
        case ERR_SENSOR_INIT:       return "SENSOR_INIT";
        case ERR_SENSOR_READ:       return "SENSOR_READ";
        case ERR_NVS_OPEN:          return "NVS_OPEN";
        case ERR_NVS_IO:            return "NVS_IO";
        case ERR_WIFI_DISCONNECTED: return "WIFI_DISCONNECTED";
        case ERR_HTTP_FAIL:         return "HTTP_FAIL";
        case ERR_JSON_PARSE:        return "JSON_PARSE";
        default:                    return "UNKNOWN";
    }
}

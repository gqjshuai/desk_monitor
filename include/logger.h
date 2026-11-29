#pragma once

#include <Arduino.h>
#include "config.h"

#define LOG_LEVEL_NONE   0
#define LOG_LEVEL_ERROR  1
#define LOG_LEVEL_WARN   2
#define LOG_LEVEL_INFO   3
#define LOG_LEVEL_DEBUG  4

#ifndef APP_LOG_LEVEL
#define APP_LOG_LEVEL LOG_LEVEL_INFO
#endif

#define LOG_INIT(baud) do { Serial.begin(baud); } while (0)

#define LOG_OUTPUT(level_char, tag, fmt, ...) \
    do { \
        Serial.printf("[%lu][%c][%s] " fmt "\r\n", (unsigned long)millis(), (level_char), (tag), ##__VA_ARGS__); \
    } while (0)

#if APP_LOG_LEVEL >= LOG_LEVEL_ERROR
#define LOG_E(tag, fmt, ...) LOG_OUTPUT('E', tag, fmt, ##__VA_ARGS__)
#else
#define LOG_E(tag, fmt, ...) ((void)0)
#endif

#if APP_LOG_LEVEL >= LOG_LEVEL_WARN
#define LOG_W(tag, fmt, ...) LOG_OUTPUT('W', tag, fmt, ##__VA_ARGS__)
#else
#define LOG_W(tag, fmt, ...) ((void)0)
#endif

#if APP_LOG_LEVEL >= LOG_LEVEL_INFO
#define LOG_I(tag, fmt, ...) LOG_OUTPUT('I', tag, fmt, ##__VA_ARGS__)
#else
#define LOG_I(tag, fmt, ...) ((void)0)
#endif

#if APP_LOG_LEVEL >= LOG_LEVEL_DEBUG
#define LOG_D(tag, fmt, ...) LOG_OUTPUT('D', tag, fmt, ##__VA_ARGS__)
#else
#define LOG_D(tag, fmt, ...) ((void)0)
#endif

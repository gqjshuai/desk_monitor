#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
  BTN_EVT_NONE = 0,
  BTN_EVT_SHORT_CLICK,
  BTN_EVT_LONG_PRESS
} btn_event_t;

typedef struct {
  bool is_pressed;
  uint32_t hold_ms;
} btn_snapshot_t;

void button_driver_init(void);
btn_event_t button_driver_poll(uint32_t now_ms, btn_snapshot_t *out_snapshot);

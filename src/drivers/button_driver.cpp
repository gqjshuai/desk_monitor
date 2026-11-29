#include "button_driver.h"

#include <Arduino.h>
#include "config.h"

static bool s_pressed = false;
static bool s_long_fired = false;
static uint32_t s_press_start_ms = 0;

void button_driver_init(void) {
  pinMode(PIN_BTN_BOOT, INPUT_PULLUP);
  s_pressed = false;
  s_long_fired = false;
  s_press_start_ms = 0;
}

btn_event_t button_driver_poll(uint32_t now_ms, btn_snapshot_t *out_snapshot) {
  btn_event_t event = BTN_EVT_NONE;
  uint32_t hold_ms = 0;
  if (digitalRead(PIN_BTN_BOOT) == LOW) {
    if (!s_pressed) {
      s_press_start_ms = now_ms;
      s_pressed = true;
      s_long_fired = false;
    }
    hold_ms = (uint32_t)(now_ms - s_press_start_ms);
    if (!s_long_fired && hold_ms >= BTN_LONG_RESET_MS) {
      s_long_fired = true;
      event = BTN_EVT_LONG_PRESS;
    }
  } else if (s_pressed) {
    const uint32_t duration = (uint32_t)(now_ms - s_press_start_ms);
    if (!s_long_fired && duration >= BTN_DEBOUNCE_MS && duration < BTN_LONG_RESET_MS) {
      event = BTN_EVT_SHORT_CLICK;
    }
    s_pressed = false;
    s_long_fired = false;
  }

  if (out_snapshot != nullptr) {
    out_snapshot->is_pressed = s_pressed;
    out_snapshot->hold_ms = hold_ms;
  }
  return event;
}

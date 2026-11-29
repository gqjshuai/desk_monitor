#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "err_codes.h"

err_code_t oled_driver_init(bool initial_dim, uint8_t *out_addr);
void oled_driver_set_dim(bool dim_mode);
void oled_driver_clear(void);
void oled_driver_draw_text(int16_t x, int16_t y, uint8_t text_size, const char *text);
void oled_driver_draw_hline(int16_t x, int16_t y, int16_t w);
void oled_driver_flush(void);

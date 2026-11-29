#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "err_codes.h"

err_code_t i2c_bus_init(void);
bool i2c_bus_probe(uint8_t addr);

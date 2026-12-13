#pragma once
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
typedef int i2c_port_t;
esp_err_t i2c_master_write_read_device(i2c_port_t port, uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r,
                                       size_t rn, TickType_t wait); /* fails: no I2C devices */

#pragma once
/* PC simulator: there is no serial port; nothing is received. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
typedef int uart_port_t;
#define UART_NUM_0 0
bool uart_is_driver_installed(uart_port_t port);
esp_err_t uart_driver_install(uart_port_t port, int rx, int tx, int qn, void *q, int flags);
int uart_read_bytes(uart_port_t port, void *buf, uint32_t n, TickType_t wait);
int uart_write_bytes(uart_port_t port, const void *buf, size_t n);

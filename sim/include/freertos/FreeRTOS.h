#pragma once
/* PC simulator: just enough FreeRTOS for the game files (one tick = 1 ms). */
#include <stdint.h>
typedef uint32_t TickType_t;
typedef long BaseType_t;
typedef unsigned long UBaseType_t;
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define portMAX_DELAY     ((TickType_t)0xffffffffUL)
#define portTICK_PERIOD_MS 1
#define pdTRUE  1
#define pdFALSE 0
#define pdPASS  1
#define pdFAIL  0

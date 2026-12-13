#pragma once
/* PC simulator: the parts of the SenseCAP Watcher BSP the apps' own files use. */
#include <time.h>
#include "driver/i2c.h"
#include "esp_err.h"
#include "lvgl.h"
#define BSP_GENERAL_I2C_NUM 0
esp_err_t bsp_rtc_init(void);
esp_err_t bsp_rtc_get_time(struct tm *t); /* the PC's local time */
esp_err_t bsp_rtc_set_time(struct tm *t); /* ignored */
esp_err_t bsp_lcd_brightness_set(int percent);

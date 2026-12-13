/* Screen to the PC over the serial port (see screen_stream.h). */
#include "screen_stream.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "screen";

#define PORT        UART_NUM_0
#define LOG_BAUD    115200
#define TX_BUF      (32 * 1024)
#define STRIP_ROWS  16
#define MAX_DIRTY   8
#define ALIVE_MS    3000

static lv_disp_drv_t *s_drv;
static void (*s_flush)(lv_disp_drv_t *, const lv_area_t *, lv_color_t *);
static uint16_t *s_fb;            /* copy of the screen, as LVGL drew it */
static int s_w, s_h;
static volatile bool s_on;
static volatile int64_t s_alive_us;
static volatile bool s_start, s_stop;
static uint32_t s_baud;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static lv_area_t s_dirty[MAX_DIRTY];
static int s_dirty_n;
static vprintf_like_t s_old_log;
static uint8_t *s_out;            /* one packet */

static int quiet_log(const char *fmt, va_list ap) { return 0; }

static void dirty_add(const lv_area_t *a)
{
    taskENTER_CRITICAL(&s_lock);
    for (int i = 0; i < s_dirty_n; i++)
        if (_lv_area_is_on(&s_dirty[i], a))
        {
            _lv_area_join(&s_dirty[i], &s_dirty[i], a);
            taskEXIT_CRITICAL(&s_lock);
            return;
        }
    if (s_dirty_n < MAX_DIRTY)
        s_dirty[s_dirty_n++] = *a;
    else
        _lv_area_join(&s_dirty[MAX_DIRTY - 1], &s_dirty[MAX_DIRTY - 1], a);
    taskEXIT_CRITICAL(&s_lock);
}

static void flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *map)
{
    if (s_on && s_fb)
    {
        int w = lv_area_get_width(area);
        for (int y = area->y1; y <= area->y2; y++)
            memcpy(&s_fb[y * s_w + area->x1], &map[(y - area->y1) * w], w * 2);
        dirty_add(area);
    }
    s_flush(drv, area, map);
}

/* Run-length codes the w x h block at (x, y) of s_fb into dst; returns bytes. */
static size_t encode(int x, int y, int w, int h, uint8_t *dst)
{
    uint8_t *o = dst;
    int n = w * h, i = 0;
#define PX(k) (s_fb[(y + (k) / w) * s_w + x + (k) % w])
    while (i < n)
    {
        uint16_t v = PX(i);
        int r = 1;
        while (i + r < n && r < 129 && PX(i + r) == v)
            r++;
        if (r >= 2)
        {
            *o++ = (uint8_t)(0x80 + r - 2);
            memcpy(o, &v, 2);
            o += 2;
            i += r;
            continue;
        }
        /* literals until the next run of 2 (at least one: r was 1) */
        int start = i, c = 0;
        while (i < n && c < 128 && !(i + 1 < n && PX(i + 1) == PX(i)))
        {
            i++;
            c++;
        }
        *o++ = (uint8_t)(c - 1);
        for (int k = start; k < start + c; k++)
        {
            uint16_t p = PX(k);
            memcpy(o, &p, 2);
            o += 2;
        }
    }
#undef PX
    return o - dst;
}

static void send_rect(const lv_area_t *a)
{
    int w = lv_area_get_width(a);
    for (int y = a->y1; y <= a->y2 && s_on; y += STRIP_ROWS)
    {
        int h = LV_MIN(STRIP_ROWS, a->y2 - y + 1);
        uint8_t *p = s_out + 22;
        size_t n = encode(a->x1, y, w, h, p);
        uint16_t sum = 0;
        for (size_t k = 0; k < n; k++)
            sum += p[k];
        uint32_t t = (uint32_t)(esp_timer_get_time() / 1000);
        uint8_t *hd = s_out;
        memcpy(hd, "\xA5\x5AWS", 4);
        hd[4] = 1;
        hd[5] = 0;
        uint16_t v[4] = { (uint16_t)a->x1, (uint16_t)y, (uint16_t)w, (uint16_t)h };
        memcpy(hd + 6, v, 8);
        memcpy(hd + 14, &t, 4);
        uint32_t n32 = (uint32_t)n;
        memcpy(hd + 18, &n32, 4);
        memcpy(p + n, &sum, 2);
        uart_write_bytes(PORT, s_out, 22 + n + 2);
    }
}

static void begin(void)
{
    char reply[40];
    int len = snprintf(reply, sizeof(reply), "SCREEN OK %lu\n", (unsigned long)s_baud);
    uart_write_bytes(PORT, reply, len);
    uart_wait_tx_done(PORT, pdMS_TO_TICKS(200));
    s_old_log = esp_log_set_vprintf(quiet_log);
    uart_set_baudrate(PORT, s_baud);
    vTaskDelay(pdMS_TO_TICKS(200)); /* the PC switches its side meanwhile */
    s_alive_us = esp_timer_get_time();
    taskENTER_CRITICAL(&s_lock);
    s_dirty_n = 0;
    taskEXIT_CRITICAL(&s_lock);
    s_on = true;
    /* Draw everything once so the copy is complete. */
    if (lvgl_port_lock(0))
    {
        lv_obj_invalidate(lv_scr_act());
        lv_obj_invalidate(lv_layer_top());
        lv_obj_invalidate(lv_layer_sys());
        lvgl_port_unlock();
    }
}

static void end(void)
{
    s_on = false;
    uart_wait_tx_done(PORT, pdMS_TO_TICKS(500));
    uart_set_baudrate(PORT, LOG_BAUD);
    if (s_old_log)
        esp_log_set_vprintf(s_old_log);
    s_old_log = NULL;
    ESP_LOGI(TAG, "screen stream stopped");
}

static void send_task(void *arg)
{
    for (;;)
    {
        if (s_start)
        {
            s_start = false;
            if (!s_on)
                begin();
        }
        if (s_on && (s_stop || esp_timer_get_time() - s_alive_us > ALIVE_MS * 1000LL))
        {
            s_stop = false;
            end();
        }
        s_stop = false;
        if (!s_on)
        {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        lv_area_t d[MAX_DIRTY];
        taskENTER_CRITICAL(&s_lock);
        int n = s_dirty_n;
        memcpy(d, s_dirty, n * sizeof(lv_area_t));
        s_dirty_n = 0;
        taskEXIT_CRITICAL(&s_lock);
        for (int i = 0; i < n; i++)
            send_rect(&d[i]);
        if (!n)
            vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void read_task(void *arg)
{
    char line[48];
    int len = 0;
    for (;;)
    {
        uint8_t c;
        if (uart_read_bytes(PORT, &c, 1, portMAX_DELAY) != 1)
            continue;
        screen_stream_rx();
        if (c == '\r' || c == '\n')
        {
            line[len] = 0;
            if (len)
                screen_stream_line(line);
            len = 0;
        }
        else if (len < (int)sizeof(line) - 1)
            line[len++] = (char)c;
    }
}

void screen_stream_rx(void)
{
    s_alive_us = esp_timer_get_time();
}

bool screen_stream_line(const char *line)
{
    if (strncmp(line, "SCREEN", 6) != 0)
        return false;
    if (strstr(line, "OFF"))
    {
        s_stop = true;
        return true;
    }
    unsigned long baud = strtoul(line + 6, NULL, 10);
    s_baud = baud >= 115200 && baud <= 5000000 ? baud : 2000000;
    s_start = true;
    return true;
}

void screen_stream_init(lv_disp_t *disp, bool own_reader)
{
    if (!disp || s_drv)
        return;
    s_w = disp->driver->hor_res;
    s_h = disp->driver->ver_res;
    s_fb = heap_caps_calloc((size_t)s_w * s_h, 2, MALLOC_CAP_SPIRAM);
    s_out = heap_caps_malloc(22 + STRIP_ROWS * s_w * 2 + STRIP_ROWS * s_w / 128 + 64, MALLOC_CAP_SPIRAM);
    if (!s_fb || !s_out)
    {
        ESP_LOGE(TAG, "out of memory");
        return;
    }
    if (!uart_is_driver_installed(PORT) && uart_driver_install(PORT, 256, TX_BUF, 0, NULL, 0) != ESP_OK)
    {
        ESP_LOGE(TAG, "cannot use the serial port");
        return;
    }
    s_drv = disp->driver;
    s_flush = s_drv->flush_cb;
    s_drv->flush_cb = flush_cb;
    xTaskCreate(send_task, "screen_send", 4096, NULL, 2, NULL);
    if (own_reader)
        xTaskCreate(read_task, "screen_read", 3072, NULL, 3, NULL);
}

/*
 * PLAKORO HP tool for the SenseCAP Watcher.
 *
 * The knob is read directly (iot_knob + iot_button) instead of as an LVGL
 * encoder, so that each detent maps to exactly one +/-10 step and a 2 s hold
 * can be told apart from a short press. Events are queued and handed to the
 * UI from a task that holds the LVGL lock.
 */
#include <assert.h>
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include <stdio.h>

#include "sensecap-watcher.h"
#include "iot_button.h"
#include "iot_knob.h"

#include "battle_gfx.h"
#include "sd_assets.h"
#include "screen_stream.h"
#include "sprite_store.h"
#include "ui.h"

static const char *TAG = "main";

/* Set to 0 if turning the knob counter-clockwise lowers HP on your unit. */
#define KNOB_LEFT_IS_CCW 1

#define KNOB_LONG_PRESS_MS 2000

static QueueHandle_t s_input_q;
static volatile bool s_long_fired;

static void post_input(ui_input_t in)
{
    xQueueSend(s_input_q, &in, 0);
}

static void knob_left_cb(void *arg, void *data)
{
    post_input(KNOB_LEFT_IS_CCW ? UI_IN_CCW : UI_IN_CW);
}

static void knob_right_cb(void *arg, void *data)
{
    post_input(KNOB_LEFT_IS_CCW ? UI_IN_CW : UI_IN_CCW);
}

static void btn_down_cb(void *arg, void *data)
{
    s_long_fired = false;
}

static void btn_long_cb(void *arg, void *data)
{
    s_long_fired = true;
    post_input(UI_IN_LONG);
}

static void btn_up_cb(void *arg, void *data)
{
    if (!s_long_fired)
        post_input(UI_IN_CLICK);
    post_input(UI_IN_UP);
}

/* This app runs from an OTA slot and the launcher (home screen) lives in the
 * factory partition. Point the next boot back at the launcher as soon as we
 * start, so any restart or power-on returns to the home screen. */
static void boot_launcher_next(void)
{
    const esp_partition_t *home = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    if (home == NULL || home == esp_ota_get_running_partition())
        return; /* no launcher installed, or flashed as a standalone app */
    esp_err_t err = esp_ota_set_boot_partition(home);
    if (err != ESP_OK)
        ESP_LOGW(TAG, "could not select launcher for next boot: %s", esp_err_to_name(err));
}

void app_go_home(void)
{
    ESP_LOGI(TAG, "back to launcher");
    bsp_lcd_brightness_set(0);
    esp_restart();
}

/* Set when the power could not be cut (USB connected): the screen stays dark
 * until the knob is pressed, which restarts into the home screen. */
static volatile bool s_standby;

/* On battery this powers the Watcher off. With USB connected the board stays
 * powered, so we are still running a second later: go to screen-off standby.
 * Unplugging USB during standby then turns the Watcher off. */
void app_shutdown(void)
{
    ESP_LOGI(TAG, "shutdown");
    bsp_lcd_brightness_set(0);
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(50));
    bsp_system_shutdown();
    vTaskDelay(pdMS_TO_TICKS(1000));

    ESP_LOGI(TAG, "still powered (USB connected): screen-off standby, press knob to wake");
    s_standby = true;
}

static void input_init(void)
{
    const knob_config_t knob_cfg = {
        .default_direction = 0,
        .gpio_encoder_a = BSP_KNOB_A,
        .gpio_encoder_b = BSP_KNOB_B,
    };
    knob_handle_t knob = iot_knob_create(&knob_cfg);
    assert(knob != NULL);
    iot_knob_register_cb(knob, KNOB_LEFT, knob_left_cb, NULL);
    iot_knob_register_cb(knob, KNOB_RIGHT, knob_right_cb, NULL);

    const button_config_t btn_cfg = {
        .type = BUTTON_TYPE_CUSTOM,
        .long_press_time = KNOB_LONG_PRESS_MS,
        .short_press_time = 200,
        .custom_button_config = {
            .active_level = 0,
            .button_custom_init = bsp_knob_btn_init,
            .button_custom_deinit = bsp_knob_btn_deinit,
            .button_custom_get_key_value = bsp_knob_btn_get_key_value,
        },
    };
    button_handle_t btn = iot_button_create(&btn_cfg);
    assert(btn != NULL);
    iot_button_register_cb(btn, BUTTON_PRESS_DOWN, btn_down_cb, NULL);
    iot_button_register_cb(btn, BUTTON_LONG_PRESS_START, btn_long_cb, NULL);
    iot_button_register_cb(btn, BUTTON_PRESS_UP, btn_up_cb, NULL);
}

static void input_task(void *arg)
{
    static const char *names[] = { "CW", "CCW", "CLICK", "LONG", "UP" };
    ui_input_t in;
    for (;;)
    {
        if (xQueueReceive(s_input_q, &in, portMAX_DELAY) != pdTRUE)
            continue;
        ESP_LOGI(TAG, "knob %s", names[in]);
        if (s_standby)
        {
            /* Restart re-latches the system power and gives a clean start. */
            if (in == UI_IN_CLICK)
                esp_restart();
            continue;
        }
        if (lvgl_port_lock(0))
        {
            ui_handle_input(in);
            lvgl_port_unlock();
        }
    }
}

void app_main(void)
{
    boot_launcher_next();
    esp_io_expander_handle_t io_exp = bsp_io_expander_init();
    assert(io_exp != NULL);
    lv_disp_t *disp = bsp_lvgl_init();
    assert(disp != NULL);
    /* The screen to the PC on request (watcher-launcher tools/screen_view.py). */
    screen_stream_init(disp, true);

    /* Pictures come from the memory card; copy updated packs there first. */
    sd_assets_start();
    sprite_store_init(); /* portraits fall back to placeholders if this fails */
    bgfx_init();         /* type pictures; names are shown instead if this fails */

    s_input_q = xQueueCreate(32, sizeof(ui_input_t));
    assert(s_input_q != NULL);
    input_init();

    if (lvgl_port_lock(0))
    {
        ui_init();
        lvgl_port_unlock();
    }

    xTaskCreate(input_task, "input", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "PLAKORO HP ready");
}

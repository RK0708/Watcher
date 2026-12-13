/* PC simulator: what plakoro-hp's main.c does on the Watcher. */
#include "sim_app.h"

#include "battle_gfx.h"
#include "esp_log.h"
#include "esp_system.h"
#include "sd_assets.h"
#include "sprite_store.h"
#include "ui.h"

const wchar_t SIM_APP_TITLE[] = L"Watcher 模擬器 – PLAKORO HP";
const int SIM_CLICK_MIN_MS = 0, SIM_CLICK_MAX_MS = 0; /* as main.c: any press short of the long press */

void sim_app_start(void)
{
    sd_assets_start();
    sprite_store_init();
    bgfx_init();
    ui_init();
}

void sim_app_input(sim_input_t in)
{
    static const char *names[] = { "CW", "CCW", "CLICK", "LONG", "UP" };
    ESP_LOGI("main", "knob %s", names[in]);
    ui_handle_input((ui_input_t)in); /* the same order */
}

void sim_app_stop(void)
{
}

void app_go_home(void)
{
    ESP_LOGI("main", "back to launcher");
    esp_restart();
}

void app_shutdown(void)
{
    ESP_LOGI("main", "shutdown");
    sim_quit();
}

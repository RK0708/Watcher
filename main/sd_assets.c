/* Identical in plakoro-hp and watcher-dungeon: keep the two copies in step.
 * See sd_assets.h. */
#include "sd_assets.h"

#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "driver/sdspi_host.h"
#include "esp_vfs_fat.h"
#include "esp_heap_caps.h"
#include <stdlib.h>
#include "esp_log.h"

#include "sensecap-watcher.h"

static const char *TAG = "sd_assets";

#define SD_DIR  DRV_BASE_PATH_SD "/WATCHER" /* FAT without long names: 8.3 only */
#define CHUNK   (16 * 1024)

/* Pack files in /sdcard/WATCHER/, copied there with a card reader (see
 * sd_assets.h). */
static const char *const PACK_NAMES[SD_PACK_COUNT] = {
    [SD_PACK_SPRITES] = "SPRITES",
    [SD_PACK_BATTLE] = "BATTLE",
    [SD_PACK_OBJECTS] = "OBJECTS",
    [SD_PACK_FONTS] = "FONTS",
    [SD_PACK_TEXTURES] = "TEXTURES",
    [SD_PACK_MOVEFX] = "MOVEFX",
    [SD_PACK_INTRO] = "INTRO",
};

static sdmmc_card_t *s_card;
static SemaphoreHandle_t s_read_lock; /* guards s_bounce */
static uint8_t *s_bounce;              /* CHUNK bytes, internal DMA-capable RAM */
static bool s_mounted;

static void path(char *out, size_t len, sd_pack_t p)
{
    snprintf(out, len, "%s/%s.BIN", SD_DIR, PACK_NAMES[p]);
}

bool sd_assets_mount(void)
{
    if (s_mounted)
        return true;
    if (!bsp_sdcard_is_inserted())
    {
        ESP_LOGW(TAG, "no memory card: no pictures");
        return false;
    }
    /* Mounted here rather than with bsp_sdcard_init(): that aborts the app on
     * any error, and the first card init now and then fails with a CRC error. */
    if (bsp_spi_bus_init() != ESP_OK) /* already set up by bsp_lvgl_init() */
        return false;
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = BSP_SD_SPI_NUM;
    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.gpio_cs = BSP_SD_SPI_CS;
    slot.host_id = host.slot;
    const esp_vfs_fat_sdmmc_mount_config_t mount = {
        .format_if_mount_failed = false, /* never wipe the user's card */
        .max_files = 4,
        .allocation_unit_size = 16 * 1024,
    };
    esp_err_t err = ESP_FAIL;
    for (int attempt = 1; attempt <= 3 && err != ESP_OK; attempt++)
    {
        err = esp_vfs_fat_sdspi_mount(DRV_BASE_PATH_SD, &host, &slot, &mount, &s_card);
        if (err != ESP_OK)
        {
            ESP_LOGW(TAG, "memory card mount attempt %d: %s", attempt, esp_err_to_name(err));
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }
    if (err != ESP_OK)
    {
        ESP_LOGW(TAG, "memory card not readable: no pictures");
        return false;
    }
    s_read_lock = xSemaphoreCreateMutex();
    s_bounce = heap_caps_malloc(CHUNK, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (s_read_lock == NULL || s_bounce == NULL)
    {
        ESP_LOGE(TAG, "out of memory");
        return false;
    }
    mkdir(SD_DIR, 0777); /* fails harmlessly if it exists */
    s_mounted = true;
    return true;
}

FILE *sd_assets_open(sd_pack_t pack)
{
    if (!s_mounted || pack < 0 || pack >= SD_PACK_COUNT)
        return NULL;
    char fn[48];
    path(fn, sizeof(fn), pack);
    FILE *f = fopen(fn, "rb");
    if (f == NULL)
        ESP_LOGW(TAG, "%s not on the memory card", fn);
    return f;
}

/* Reads go through one internal-RAM buffer: fread() would fetch 128 bytes at a
 * time, and the card driver reads straight into PSRAM only sector by sector.
 * Large reads into a DMA-capable buffer use multi-sector transfers. */
bool sd_assets_read(FILE *f, uint32_t off, void *buf, uint32_t n)
{
    if (f == NULL || s_read_lock == NULL)
        return false;
    xSemaphoreTake(s_read_lock, portMAX_DELAY);
    int fd = fileno(f);
    bool ok = lseek(fd, off, SEEK_SET) == (off_t)off;
    uint8_t *dst = buf;
    while (ok && n > 0)
    {
        uint32_t k = n < CHUNK ? n : CHUNK;
        ok = read(fd, s_bounce, k) == (ssize_t)k;
        if (ok)
        {
            memcpy(dst, s_bounce, k);
            dst += k;
            n -= k;
        }
    }
    xSemaphoreGive(s_read_lock);
    return ok;
}

#define LOAD_PIECE (64 * 1024)
void (*sd_assets_progress)(uint32_t n);

uint8_t *sd_assets_load(sd_pack_t pack, const char *magic, uint32_t *size)
{
    FILE *f = sd_assets_open(pack);
    if (!f)
    {
        ESP_LOGE(TAG, "%s.BIN missing: copy it to the card (tools\\copy_to_card.ps1)", PACK_NAMES[pack]);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    uint8_t *data = n > 8 ? heap_caps_malloc(n, MALLOC_CAP_SPIRAM) : NULL;
    bool ok = data != NULL;
    /* in pieces, so a loading screen can show how far it is */
    for (long at = 0; ok && at < n; at += LOAD_PIECE)
    {
        uint32_t k = n - at < LOAD_PIECE ? (uint32_t)(n - at) : LOAD_PIECE;
        ok = sd_assets_read(f, (uint32_t)at, data + at, k);
        if (ok && sd_assets_progress)
            sd_assets_progress(k);
    }
    ok = ok && memcmp(data, magic, 4) == 0;
    fclose(f);
    if (!ok)
    {
        ESP_LOGE(TAG, "%s.BIN unreadable or not a pack", PACK_NAMES[pack]);
        free(data);
        return NULL;
    }
    *size = (uint32_t)n;
    return data;
}

void sd_assets_start(void)
{
    if (!sd_assets_mount())
        return;
    for (int p = 0; p < SD_PACK_COUNT; p++)
    {
        char fn[48];
        struct stat st;
        path(fn, sizeof(fn), p);
        if (stat(fn, &st) == 0)
            ESP_LOGI(TAG, "%s: %ld bytes on the card", fn, (long)st.st_size);
        else
            ESP_LOGW(TAG, "%s missing: copy it to the card (tools\\copy_to_card.ps1)", fn);
    }
}

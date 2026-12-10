/* Identical in plakoro-hp and watcher-dungeon: keep the two copies in step.
 * See sd_assets.h. */
#include "sd_assets.h"

#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "driver/sdspi_host.h"
#include "esp_crc.h"
#include "esp_vfs_fat.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_timer.h"

#include "esp_lvgl_port.h"
#include "fonts.h"
#include "sensecap-watcher.h"

static const char *TAG = "sd_assets";

#define SD_DIR  DRV_BASE_PATH_SD "/WATCHER" /* FAT without long names: 8.3 only */
#define CHUNK   (16 * 1024)

typedef struct
{
    const char *name;   /* file name without extension */
    uint32_t offset;    /* in the storage partition */
    uint32_t max;       /* most bytes the pack may take there */
    char magic[4];
} pack_def_t;

/* Keep offsets and sizes in step with both apps' tools/flash_app.ps1. */
static const pack_def_t PACKS[SD_PACK_COUNT] = {
    [SD_PACK_SPRITES] = { "SPRITES", 0x000000, 0x800000, { 'P', 'K', 'S', 'P' } },
    [SD_PACK_BATTLE] = { "BATTLE", 0x800000, 0x0F0000, { 'P', 'K', 'B', 'I' } },
};

/* Both packs start with: char magic[4]; u32 version, count, total. */
typedef struct
{
    char magic[4];
    uint32_t version, count, total;
} pack_hdr_t;

static sdmmc_card_t *s_card;
static SemaphoreHandle_t s_read_lock; /* guards s_bounce */
static uint8_t *s_bounce;              /* CHUNK bytes, internal DMA-capable RAM */
static bool s_mounted;
static bool s_checked;
static bool s_pending[SD_PACK_COUNT];
static uint32_t s_size[SD_PACK_COUNT]; /* pack size in flash, 0 = none there */
static uint32_t s_crc[SD_PACK_COUNT];

static void path(char *out, size_t len, sd_pack_t p, const char *ext)
{
    snprintf(out, len, "%s/%s.%s", SD_DIR, PACKS[p].name, ext);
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

/* Size and CRC of a pack in the storage partition; false if there is none. */
static bool flash_pack(sd_pack_t p, uint32_t *size, uint32_t *crc)
{
    const esp_partition_t *part =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "storage");
    const pack_def_t *d = &PACKS[p];
    pack_hdr_t h;
    if (part == NULL || part->size < d->offset + d->max ||
        esp_partition_read(part, d->offset, &h, sizeof(h)) != ESP_OK ||
        memcmp(h.magic, d->magic, 4) != 0 || h.total < sizeof(h) || h.total > d->max)
        return false;

    uint8_t *buf = heap_caps_malloc(CHUNK, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (buf == NULL)
        return false;
    uint32_t c = 0;
    bool ok = true;
    for (uint32_t off = 0; off < h.total && ok; off += CHUNK)
    {
        uint32_t n = h.total - off < CHUNK ? h.total - off : CHUNK;
        ok = esp_partition_read(part, d->offset + off, buf, n) == ESP_OK;
        c = esp_crc32_le(c, buf, n);
    }
    heap_caps_free(buf);
    *size = h.total;
    *crc = c;
    return ok;
}

/* True if the card holds this exact pack (same size and CRC as recorded). */
static bool card_has(sd_pack_t p, uint32_t size, uint32_t crc)
{
    char fn[48];
    struct stat st;
    path(fn, sizeof(fn), p, "BIN");
    if (stat(fn, &st) != 0 || (uint32_t)st.st_size != size)
        return false;
    path(fn, sizeof(fn), p, "CRC");
    FILE *f = fopen(fn, "r");
    if (f == NULL)
        return false;
    unsigned long s = 0, c = 0;
    bool same = fscanf(f, "%lu %lx", &s, &c) == 2 && s == size && c == crc;
    fclose(f);
    return same;
}

int sd_assets_pending(void)
{
    if (!s_mounted)
        return 0;
    if (!s_checked)
    {
        int64_t t0 = esp_timer_get_time();
        for (int p = 0; p < SD_PACK_COUNT; p++)
        {
            if (!flash_pack(p, &s_size[p], &s_crc[p]))
            {
                s_size[p] = 0; /* nothing in flash: leave the card as it is */
                continue;
            }
            s_pending[p] = !card_has(p, s_size[p], s_crc[p]);
            ESP_LOGI(TAG, "%s: %u bytes, crc %08lx, %s", PACKS[p].name, (unsigned)s_size[p],
                     (unsigned long)s_crc[p], s_pending[p] ? "copy to card" : "card up to date");
        }
        s_checked = true;
        ESP_LOGI(TAG, "checked in %lld ms", (esp_timer_get_time() - t0) / 1000);
    }
    int n = 0;
    for (int p = 0; p < SD_PACK_COUNT; p++)
        n += s_pending[p];
    return n;
}

void sd_assets_sync(void (*progress)(int percent))
{
    if (sd_assets_pending() == 0)
        return;
    const esp_partition_t *part =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "storage");
    uint8_t *buf = heap_caps_malloc(CHUNK, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (part == NULL || buf == NULL)
    {
        heap_caps_free(buf);
        return;
    }

    uint64_t all = 0, done = 0;
    for (int p = 0; p < SD_PACK_COUNT; p++)
        if (s_pending[p])
            all += s_size[p];

    int64_t t0 = esp_timer_get_time();
    for (int p = 0; p < SD_PACK_COUNT; p++)
    {
        if (!s_pending[p])
            continue;
        char bin[48], crc[48];
        path(bin, sizeof(bin), p, "BIN");
        path(crc, sizeof(crc), p, "CRC");
        unlink(crc); /* the copy is only trusted once its CRC file is written */

        int fd = open(bin, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        bool ok = fd >= 0;
        uint32_t c = 0;
        for (uint32_t off = 0; ok && off < s_size[p]; off += CHUNK)
        {
            uint32_t n = s_size[p] - off < CHUNK ? s_size[p] - off : CHUNK;
            ok = esp_partition_read(part, PACKS[p].offset + off, buf, n) == ESP_OK &&
                 write(fd, buf, n) == (ssize_t)n;
            c = esp_crc32_le(c, buf, n);
            done += n;
            if (progress)
                progress((int)(done * 100 / all));
        }
        if (fd >= 0 && close(fd) != 0)
            ok = false;
        FILE *f;
        if (ok && c == s_crc[p] && (f = fopen(crc, "w")) != NULL)
        {
            fprintf(f, "%lu %08lx\n", (unsigned long)s_size[p], (unsigned long)c);
            ok = fclose(f) == 0;
        }
        else
        {
            ok = false;
        }
        s_pending[p] = !ok;
        ESP_LOGI(TAG, "%s: %s", PACKS[p].name, ok ? "copied to card" : "copy FAILED");
    }
    heap_caps_free(buf);
    ESP_LOGI(TAG, "copied in %lld ms", (esp_timer_get_time() - t0) / 1000);
}

FILE *sd_assets_open(sd_pack_t pack)
{
    if (!s_mounted || pack < 0 || pack >= SD_PACK_COUNT)
        return NULL;
    char fn[48];
    path(fn, sizeof(fn), pack, "BIN");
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

/* ---------------------------------------------------------- start-up screen */

static lv_obj_t *s_label;
static int s_last_pct = -1;

static void show_progress(int pct)
{
    if (pct == s_last_pct || !lvgl_port_lock(0))
        return;
    s_last_pct = pct;
    lv_label_set_text_fmt(s_label, "正在把圖片複製到記憶卡\n%d%%", pct);
    lvgl_port_unlock();
}

void sd_assets_start(void)
{
    if (!sd_assets_mount() || sd_assets_pending() == 0)
        return;
    if (lvgl_port_lock(0))
    {
        s_label = lv_label_create(lv_layer_top());
        lv_obj_set_size(s_label, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(s_label, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(s_label, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(s_label, lv_color_white(), 0);
        lv_obj_set_style_text_font(s_label, &font_cjk_20, 0);
        lv_obj_set_style_text_align(s_label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_top(s_label, 180, 0);
        lv_label_set_text(s_label, "正在把圖片複製到記憶卡\n0%");
        lvgl_port_unlock();
    }
    sd_assets_sync(show_progress);
    if (lvgl_port_lock(0))
    {
        lv_obj_del(s_label);
        s_label = NULL;
        lvgl_port_unlock();
    }
}

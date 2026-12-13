/* PC simulator: logging, time, random numbers, save data (nvs), the memory
 * card (sd_assets), app partitions and the few BSP calls the apps make,
 * standing in for ESP-IDF and the Watcher. The same file in
 * watcher-launcher, plakoro-hp and watcher-dungeon: keep the copies in step.
 * SIM_ESP_DIR (the folder holding the three projects) and SIM_RUNNING_SLOT
 * come from sim/CMakeLists.txt. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <sys/time.h>

#include "driver/i2c.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_system.h"
#include "sensecap-watcher.h"
#include "sim_app.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sd_assets.h"

/* ---- log, time, random ---- */

void sim_log(char level, const char *tag, const char *fmt, ...)
{
    static const char *colour[] = { ['E'] = "\x1b[31m", ['W'] = "\x1b[33m", ['I'] = "\x1b[32m" };
    va_list ap;
    va_start(ap, fmt);
    printf("%s%c (%lld) %s: ", colour[(int)level], level, (long long)(esp_timer_get_time() / 1000), tag);
    vprintf(fmt, ap);
    printf("\x1b[0m\n");
    va_end(ap);
    fflush(stdout);
}

const char *esp_err_to_name(esp_err_t err)
{
    switch (err)
    {
    case ESP_OK: return "ESP_OK";
    case ESP_ERR_NO_MEM: return "ESP_ERR_NO_MEM";
    case ESP_ERR_NVS_NOT_FOUND: return "ESP_ERR_NVS_NOT_FOUND";
    case ESP_ERR_NVS_INVALID_LENGTH: return "ESP_ERR_NVS_INVALID_LENGTH";
    default: return "ESP_FAIL";
    }
}

int64_t esp_timer_get_time(void)
{
    static LARGE_INTEGER f, t0;
    LARGE_INTEGER t;
    if (!f.QuadPart)
    {
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&t0);
    }
    QueryPerformanceCounter(&t);
    return (int64_t)((t.QuadPart - t0.QuadPart) * 1000000.0 / f.QuadPart);
}

static uint64_t s_rand;

/* --seed N: the same dice, first turns and so on every run. */
void sim_random_seed(uint64_t seed)
{
    s_rand = seed * 0x9E3779B97F4A7C15ULL | 1;
}

uint32_t esp_random(void)
{
    uint64_t s = s_rand;
    if (!s)
    {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        s = (uint64_t)t.QuadPart * 0x9E3779B97F4A7C15ULL | 1;
    }
    s ^= s << 13; /* xorshift64 */
    s ^= s >> 7;
    s ^= s << 17;
    s_rand = s;
    return (uint32_t)(s >> 32);
}

void vTaskDelay(TickType_t ticks)
{
    Sleep(ticks);
}

TickType_t xTaskGetTickCount(void)
{
    return (TickType_t)(esp_timer_get_time() / 1000);
}

BaseType_t xTaskCreate(void (*fn)(void *), const char *name, uint32_t stack, void *arg, UBaseType_t prio,
                       void *handle)
{
    sim_log('I', "sim", "task %s: not run in the simulator", name);
    return pdPASS;
}

/* ---- save data: <esp>/sim_save/nvs.bin, shared by the three apps ----
 * Records: u8 type, u8 namespace length, namespace, u8 key length, key,
 * u32 value length, value. Kept in memory; written out on nvs_commit(). */

enum { T_U8 = 1, T_U32, T_STR, T_BLOB };

typedef struct
{
    char ns[16], key[16];
    uint8_t type;
    uint32_t len;
    uint8_t *val;
} entry_t;

static entry_t *s_nvs;
static int s_nvs_n;
static char s_nvs_file[MAX_PATH];
static char s_open_ns[64][16]; /* handle -> namespace */
static int s_open_n;

static void nvs_load(void)
{
    /* SIM_SAVE=<file> runs on another save (tests, without touching yours). */
    const char *alt = getenv("SIM_SAVE");
    if (alt && *alt)
        snprintf(s_nvs_file, sizeof(s_nvs_file), "%s", alt);
    else
        snprintf(s_nvs_file, sizeof(s_nvs_file), "%s/sim_save/nvs.bin", SIM_ESP_DIR);
    FILE *f = fopen(s_nvs_file, "rb");
    if (!f)
        return;
    for (;;)
    {
        entry_t e = { 0 };
        uint8_t nl, kl;
        if (fread(&e.type, 1, 1, f) != 1 || fread(&nl, 1, 1, f) != 1 || nl >= 16 || fread(e.ns, 1, nl, f) != nl ||
            fread(&kl, 1, 1, f) != 1 || kl >= 16 || fread(e.key, 1, kl, f) != kl || fread(&e.len, 4, 1, f) != 1)
            break;
        e.val = malloc(e.len ? e.len : 1);
        if (fread(e.val, 1, e.len, f) != e.len)
        {
            free(e.val);
            break;
        }
        s_nvs = realloc(s_nvs, (s_nvs_n + 1) * sizeof(entry_t));
        s_nvs[s_nvs_n++] = e;
    }
    fclose(f);
}

esp_err_t nvs_flash_init(void)
{
    if (s_nvs_file[0])
        return ESP_OK;
    nvs_load();
    sim_log('I', "sim", "save data: %s (%d values)", s_nvs_file, s_nvs_n);
    return ESP_OK;
}

static entry_t *nvs_find(nvs_handle_t h, const char *key)
{
    if (h == 0 || (int)h > s_open_n)
        return NULL;
    for (int i = 0; i < s_nvs_n; i++)
        if (!strcmp(s_nvs[i].ns, s_open_ns[h - 1]) && !strcmp(s_nvs[i].key, key))
            return &s_nvs[i];
    return NULL;
}

esp_err_t nvs_open(const char *ns, nvs_open_mode_t mode, nvs_handle_t *h)
{
    if (strlen(ns) >= 16)
        return ESP_ERR_INVALID_ARG;
    bool any = false;
    for (int i = 0; i < s_nvs_n; i++)
        any |= !strcmp(s_nvs[i].ns, ns);
    if (mode == NVS_READONLY && !any)
        return ESP_ERR_NVS_NOT_FOUND; /* as on the Watcher: no such namespace yet */
    for (int i = 0; i < s_open_n; i++)
        if (!strcmp(s_open_ns[i], ns))
        {
            *h = i + 1;
            return ESP_OK;
        }
    if (s_open_n >= 64)
        return ESP_FAIL;
    strcpy(s_open_ns[s_open_n++], ns);
    *h = s_open_n;
    return ESP_OK;
}

void nvs_close(nvs_handle_t h)
{
    (void)h;
}

esp_err_t nvs_commit(nvs_handle_t h)
{
    (void)h;
    char dir[MAX_PATH];
    snprintf(dir, sizeof(dir), "%s", s_nvs_file);
    char *slash = strrchr(dir, '/');
    if (!slash || (strrchr(dir, '\\') && strrchr(dir, '\\') > slash))
        slash = strrchr(dir, '\\');
    if (slash)
    {
        *slash = 0;
        CreateDirectoryA(dir, NULL);
    }
    char tmp[MAX_PATH + 4];
    snprintf(tmp, sizeof(tmp), "%s.tmp", s_nvs_file);
    FILE *f = fopen(tmp, "wb");
    if (!f)
        return ESP_FAIL;
    for (int i = 0; i < s_nvs_n; i++)
    {
        entry_t *e = &s_nvs[i];
        uint8_t nl = (uint8_t)strlen(e->ns), kl = (uint8_t)strlen(e->key);
        fwrite(&e->type, 1, 1, f);
        fwrite(&nl, 1, 1, f);
        fwrite(e->ns, 1, nl, f);
        fwrite(&kl, 1, 1, f);
        fwrite(e->key, 1, kl, f);
        fwrite(&e->len, 4, 1, f);
        fwrite(e->val, 1, e->len, f);
    }
    fclose(f);
    return MoveFileExA(tmp, s_nvs_file, MOVEFILE_REPLACE_EXISTING) ? ESP_OK : ESP_FAIL;
}

static esp_err_t nvs_set(nvs_handle_t h, const char *key, uint8_t type, const void *v, uint32_t len)
{
    if (h == 0 || (int)h > s_open_n || strlen(key) >= 16)
        return ESP_ERR_INVALID_ARG;
    entry_t *e = nvs_find(h, key);
    if (!e)
    {
        s_nvs = realloc(s_nvs, (s_nvs_n + 1) * sizeof(entry_t));
        e = &s_nvs[s_nvs_n++];
        memset(e, 0, sizeof(*e));
        strcpy(e->ns, s_open_ns[h - 1]);
        strcpy(e->key, key);
    }
    free(e->val);
    e->type = type;
    e->len = len;
    e->val = malloc(len ? len : 1);
    memcpy(e->val, v, len);
    return ESP_OK;
}

static esp_err_t nvs_get(nvs_handle_t h, const char *key, uint8_t type, void *out, size_t *len, bool exact)
{
    entry_t *e = nvs_find(h, key);
    if (!e || e->type != type)
        return ESP_ERR_NVS_NOT_FOUND;
    if (!out)
    {
        *len = e->len;
        return ESP_OK;
    }
    if (exact ? *len != e->len : *len < e->len)
    {
        *len = e->len;
        return ESP_ERR_NVS_INVALID_LENGTH;
    }
    memcpy(out, e->val, e->len);
    *len = e->len;
    return ESP_OK;
}

esp_err_t nvs_erase_key(nvs_handle_t h, const char *key)
{
    entry_t *e = nvs_find(h, key);
    if (!e)
        return ESP_ERR_NVS_NOT_FOUND;
    free(e->val);
    *e = s_nvs[--s_nvs_n];
    return ESP_OK;
}

esp_err_t nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *v)
{
    size_t n = 1;
    return nvs_get(h, key, T_U8, v, &n, true);
}
esp_err_t nvs_set_u8(nvs_handle_t h, const char *key, uint8_t v) { return nvs_set(h, key, T_U8, &v, 1); }
esp_err_t nvs_get_u32(nvs_handle_t h, const char *key, uint32_t *v)
{
    size_t n = 4;
    return nvs_get(h, key, T_U32, v, &n, true);
}
esp_err_t nvs_set_u32(nvs_handle_t h, const char *key, uint32_t v) { return nvs_set(h, key, T_U32, &v, 4); }
esp_err_t nvs_get_str(nvs_handle_t h, const char *key, char *out, size_t *len)
{
    return nvs_get(h, key, T_STR, out, len, false);
}
esp_err_t nvs_set_str(nvs_handle_t h, const char *key, const char *v)
{
    return nvs_set(h, key, T_STR, v, (uint32_t)strlen(v) + 1);
}
esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *out, size_t *len)
{
    return nvs_get(h, key, T_BLOB, out, len, false);
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char *key, const void *v, size_t len)
{
    return nvs_set(h, key, T_BLOB, v, (uint32_t)len);
}

/* ---- memory card: the files tools\copy_to_card.ps1 would copy ---- */

static const char *const PACK_FILES[SD_PACK_COUNT] = {
    [SD_PACK_SPRITES] = "/plakoro-hp/build/sprites.bin",
    [SD_PACK_BATTLE] = "/watcher-dungeon/assets/battle_pack.bin",
    [SD_PACK_OBJECTS] = "/watcher-dungeon/assets/objects_pack.bin",
    [SD_PACK_FONTS] = "/watcher-dungeon/assets/fonts_pack.bin",
    [SD_PACK_TEXTURES] = "/watcher-dungeon/assets/textures_pack.bin",
    [SD_PACK_MOVEFX] = "/watcher-dungeon/assets/movefx_pack.bin",
};
static CRITICAL_SECTION s_read_lock;
static bool s_lock_ready;

static void pack_path(char *buf, size_t n, sd_pack_t pack)
{
    snprintf(buf, n, "%s%s", SIM_ESP_DIR, PACK_FILES[pack]);
}

bool sd_assets_mount(void)
{
    if (!s_lock_ready)
    {
        InitializeCriticalSection(&s_read_lock);
        s_lock_ready = true;
    }
    return true;
}

void sd_assets_start(void)
{
    sd_assets_mount();
    for (int p = 0; p < SD_PACK_COUNT; p++)
    {
        char fn[MAX_PATH];
        struct stat st;
        pack_path(fn, sizeof(fn), p);
        if (stat(fn, &st) == 0)
            sim_log('I', "sd", "%s: %ld bytes", fn, (long)st.st_size);
        else
            sim_log('W', "sd", "%s missing (as if not on the card)", fn);
    }
}

FILE *sd_assets_open(sd_pack_t pack)
{
    if (pack < 0 || pack >= SD_PACK_COUNT)
        return NULL;
    char fn[MAX_PATH];
    pack_path(fn, sizeof(fn), pack);
    FILE *f = fopen(fn, "rb");
    if (!f)
        sim_log('W', "sd", "%s missing", fn);
    return f;
}

bool sd_assets_read(FILE *f, uint32_t off, void *buf, uint32_t n)
{
    if (!f)
        return false;
    sd_assets_mount();
    EnterCriticalSection(&s_read_lock);
    bool ok = fseek(f, off, SEEK_SET) == 0 && fread(buf, 1, n, f) == n;
    LeaveCriticalSection(&s_read_lock);
    return ok;
}

uint8_t *sd_assets_load(sd_pack_t pack, const char *magic, uint32_t *size)
{
    FILE *f = sd_assets_open(pack);
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    uint8_t *data = n > 8 ? malloc(n) : NULL;
    bool ok = data && sd_assets_read(f, 0, data, (uint32_t)n) && memcmp(data, magic, 4) == 0;
    fclose(f);
    if (!ok)
    {
        sim_log('E', "sd", "pack %d unreadable or not a pack", pack);
        free(data);
        return NULL;
    }
    *size = (uint32_t)n;
    return data;
}

/* ---- app partitions: each is one project's simulator ---- */

static const struct
{
    const char *label, *exe, *project;
    esp_partition_subtype_t subtype;
} SLOTS[SIM_SLOT_COUNT] = {
    [SIM_SLOT_HOME] = { "factory", "/watcher-launcher/build_sim/home_sim.exe", "watcher_launcher",
                        ESP_PARTITION_SUBTYPE_APP_FACTORY },
    [SIM_SLOT_PLAKORO] = { "ota_0", "/plakoro-hp/build_sim/plakoro_sim.exe", "plakoro_hp",
                           ESP_PARTITION_SUBTYPE_APP_OTA_0 },
    [SIM_SLOT_ADVENTURE] = { "ota_1", "/watcher-dungeon/build_sim/adventure_sim.exe", "watcher_dungeon",
                             ESP_PARTITION_SUBTYPE_APP_OTA_1 },
};
static esp_partition_t s_parts[SIM_SLOT_COUNT];
static int s_boot = -1;

static void slot_exe(int slot, char *buf, size_t n)
{
    snprintf(buf, n, "%s%s", SIM_ESP_DIR, SLOTS[slot].exe);
}

static bool slot_built(int slot)
{
    char exe[MAX_PATH];
    slot_exe(slot, exe, sizeof(exe));
    return GetFileAttributesA(exe) != INVALID_FILE_ATTRIBUTES;
}

static void parts_init(void)
{
    if (s_parts[0].label[0])
        return;
    for (int i = 0; i < SIM_SLOT_COUNT; i++)
    {
        s_parts[i].type = ESP_PARTITION_TYPE_APP;
        s_parts[i].subtype = SLOTS[i].subtype;
        strcpy(s_parts[i].label, SLOTS[i].label);
    }
    /* The apps point the next boot at the home screen when they start. */
    s_boot = SIM_RUNNING_SLOT != SIM_SLOT_HOME && slot_built(SIM_SLOT_HOME) ? SIM_SLOT_HOME : SIM_RUNNING_SLOT;
}

const esp_partition_t *esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t subtype,
                                                const char *label)
{
    parts_init();
    for (int i = 0; i < SIM_SLOT_COUNT; i++)
        if (type == ESP_PARTITION_TYPE_APP && (subtype == ESP_PARTITION_SUBTYPE_ANY || subtype == SLOTS[i].subtype) &&
            (!label || !strcmp(label, SLOTS[i].label)))
            return &s_parts[i];
    return NULL;
}

const esp_partition_t *esp_ota_get_running_partition(void)
{
    parts_init();
    return &s_parts[SIM_RUNNING_SLOT];
}

esp_err_t esp_ota_get_partition_description(const esp_partition_t *p, esp_app_desc_t *desc)
{
    parts_init();
    int i = p ? (int)(p - s_parts) : -1;
    if (i < 0 || i >= SIM_SLOT_COUNT || !slot_built(i))
        return ESP_ERR_NOT_FOUND; /* that simulator is not built: as if not installed */
    memset(desc, 0, sizeof(*desc));
    strcpy(desc->project_name, SLOTS[i].project);
    strcpy(desc->version, "simulator");
    return ESP_OK;
}

esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p)
{
    parts_init();
    int i = p ? (int)(p - s_parts) : -1;
    if (i < 0 || i >= SIM_SLOT_COUNT)
        return ESP_ERR_INVALID_ARG;
    if (!slot_built(i))
        return ESP_ERR_NOT_FOUND;
    s_boot = i;
    return ESP_OK;
}

void esp_restart(void)
{
    parts_init();
    sim_log('I', "sim", "restart into %s", SLOTS[s_boot].project);
    sim_restart(s_boot);
}

bool sim_start_app(int slot, const char *args)
{
    char exe[MAX_PATH], cmd[MAX_PATH + 4200];
    slot_exe(slot, exe, sizeof(exe));
    if (!slot_built(slot))
        GetModuleFileNameA(NULL, exe, sizeof(exe)); /* not built: this one again */
    snprintf(cmd, sizeof(cmd), "\"%s\" %s", exe, args ? args : "");
    STARTUPINFOA si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    if (!CreateProcessA(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
        return false;
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return true;
}

/* ---- the BSP calls the apps' own files make ---- */

esp_err_t bsp_rtc_init(void)
{
    return ESP_OK;
}

esp_err_t bsp_rtc_get_time(struct tm *t)
{
    time_t now = time(NULL);
    localtime_s(t, &now);
    return ESP_OK;
}

esp_err_t bsp_rtc_set_time(struct tm *t)
{
    (void)t;
    return ESP_OK;
}

esp_err_t bsp_lcd_brightness_set(int percent)
{
    (void)percent;
    return ESP_OK;
}

esp_err_t i2c_master_write_read_device(i2c_port_t port, uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r,
                                       size_t rn, TickType_t wait)
{
    return ESP_FAIL;
}

bool uart_is_driver_installed(uart_port_t port) { return true; }
esp_err_t uart_driver_install(uart_port_t port, int rx, int tx, int qn, void *q, int flags) { return ESP_OK; }
int uart_read_bytes(uart_port_t port, void *buf, uint32_t n, TickType_t wait)
{
    Sleep(wait == portMAX_DELAY ? 1000 : wait);
    return 0;
}
int uart_write_bytes(uart_port_t port, const void *buf, size_t n)
{
    fwrite(buf, 1, n, stdout);
    return (int)n;
}

/* Local time as if it were UTC, like the Watcher's system clock (sim_time.h). */
time_t sim_local_time(time_t *t)
{
    time_t now = time(NULL);
    struct tm lt;
    localtime_s(&lt, &now);
    time_t v = _mkgmtime(&lt);
    if (t)
        *t = v;
    return v;
}

int settimeofday(const struct timeval *tv, const void *tz)
{
    return 0;
}

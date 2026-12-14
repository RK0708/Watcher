#include <stddef.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "sd_assets.h"
#include "sprite_store.h"

static const char *TAG = "sprites";

/* Pack layout: see tools/pack_sprites.py. .spr layout: see sprite.h. */
#define PACK_VERSION   1
#define ID_LEN         24
#define MAX_SPRITES    192 /* 73 portraits + 58 shiny ones (2026-12-12) */

/* Released sprites stay in PSRAM until the cache grows past this. */
#define CACHE_BUDGET   (1536 * 1024)

typedef struct
{
    char magic[4]; /* "PKSP" */
    uint32_t version;
    uint32_t count;
    uint32_t total;
} pack_hdr_t;

typedef struct
{
    char id[ID_LEN];
    uint32_t offset;
    uint32_t size;
} pack_entry_t;

typedef struct
{
    char magic[4]; /* "PKS1" */
    uint16_t w, h, frame_count;
    uint8_t fps, reserved0;
    uint16_t palette_count, reserved1;
    uint32_t data_size;
} spr_hdr_t;

_Static_assert(sizeof(pack_hdr_t) == 16, "pack header layout");
_Static_assert(sizeof(pack_entry_t) == 32, "pack entry layout");
_Static_assert(sizeof(spr_hdr_t) == 20, "spr header layout");

typedef struct
{
    pk_sprite_t spr; /* first, so a pk_sprite_t * leads back to its slot */
    uint8_t *blob;   /* the .spr file in PSRAM, or NULL if not loaded */
    uint16_t refs;
    uint32_t last_use;
} slot_t;

static FILE *s_file; /* SPRITES.BIN on the memory card (sd_assets.h) */
static uint32_t s_count;
static uint32_t s_total;
static pack_entry_t s_entries[MAX_SPRITES];
static slot_t s_slots[MAX_SPRITES];
static uint32_t s_cached_bytes;
static uint32_t s_clock;

bool sprite_store_init(void)
{
    s_file = sd_assets_open(SD_PACK_SPRITES);
    if (s_file == NULL)
        return false;

    pack_hdr_t h;
    struct stat st;
    if (fstat(fileno(s_file), &st) != 0 || !sd_assets_read(s_file, 0, &h, sizeof(h)) ||
        memcmp(h.magic, "PKSP", 4) != 0 || h.version != PACK_VERSION ||
        h.count > MAX_SPRITES || h.total > (uint32_t)st.st_size ||
        sizeof(h) + (uint64_t)h.count * sizeof(pack_entry_t) > h.total ||
        !sd_assets_read(s_file, sizeof(h), s_entries, h.count * sizeof(pack_entry_t)))
    {
        ESP_LOGW(TAG, "sprite pack on the memory card is damaged");
        fclose(s_file);
        s_file = NULL;
        return false;
    }

    s_count = h.count;
    s_total = h.total;
    ESP_LOGI(TAG, "%u sprites, %u bytes", (unsigned)s_count, (unsigned)s_total);
    return true;
}

/* Fills *out from a loaded .spr file; false if it is malformed. */
static bool parse(const uint8_t *b, uint32_t size, pk_sprite_t *out)
{
    spr_hdr_t h;
    if (size < sizeof(h))
        return false;
    memcpy(&h, b, sizeof(h));
    if (memcmp(h.magic, "PKS1", 4) != 0 || h.w == 0 || h.h == 0 ||
        h.frame_count == 0 || h.palette_count == 0 || h.palette_count > 256)
        return false;

    uint32_t pal_bytes = ((uint32_t)h.palette_count * 3 + 3) & ~3u;
    uint64_t need = sizeof(h) + pal_bytes + (uint64_t)h.frame_count * 4 + h.data_size;
    if (need > size)
        return false;

    const uint32_t *offsets = (const uint32_t *)(b + sizeof(h) + pal_bytes);
    for (uint32_t i = 0; i < h.frame_count; i++)
        if (offsets[i] >= h.data_size)
            return false;

    out->w = h.w;
    out->h = h.h;
    out->frame_count = h.frame_count;
    out->fps = h.fps;
    out->palette_count = h.palette_count;
    out->palette = b + sizeof(h);
    out->frame_offsets = offsets;
    out->data = (const uint8_t *)offsets + (uint32_t)h.frame_count * 4;
    return true;
}

static void unload(uint32_t i)
{
    heap_caps_free(s_slots[i].blob);
    s_slots[i].blob = NULL;
    s_cached_bytes -= s_entries[i].size;
}

/* Frees least recently used unreferenced sprites until 'extra' more bytes fit
 * in the budget (or nothing more can be freed). */
static void trim_cache(uint32_t extra)
{
    while (s_cached_bytes + extra > CACHE_BUDGET)
    {
        int victim = -1;
        for (uint32_t i = 0; i < s_count; i++)
            if (s_slots[i].blob && s_slots[i].refs == 0 &&
                (victim < 0 || s_slots[i].last_use < s_slots[victim].last_use))
                victim = (int)i;
        if (victim < 0)
            return;
        unload((uint32_t)victim);
    }
}

const pk_sprite_t *sprite_store_acquire(const char *id)
{
    if (s_file == NULL || id == NULL)
        return NULL;

    for (uint32_t i = 0; i < s_count; i++)
    {
        const pack_entry_t *e = &s_entries[i];
        if (strncmp(e->id, id, ID_LEN) != 0)
            continue;

        slot_t *s = &s_slots[i];
        if (s->blob == NULL)
        {
            if (e->offset % 4 != 0 || (uint64_t)e->offset + e->size > s_total)
            {
                ESP_LOGW(TAG, "sprite '%s' has a bad index entry", id);
                return NULL;
            }
            trim_cache(e->size);
            s->blob = heap_caps_malloc(e->size, MALLOC_CAP_SPIRAM);
            if (s->blob == NULL)
            {
                /* PSRAM is short or in pieces: drop every cached portrait
                 * nobody shows and try once more. */
                trim_cache(CACHE_BUDGET + 1);
                s->blob = heap_caps_malloc(e->size, MALLOC_CAP_SPIRAM);
            }
            if (s->blob == NULL)
            {
                ESP_LOGE(TAG, "out of memory loading '%s' (%u bytes; PSRAM free %u, largest block %u, cached %u)",
                         id, (unsigned)e->size, (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                         (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM), (unsigned)s_cached_bytes);
                return NULL;
            }
            s_cached_bytes += e->size;
            if (!sd_assets_read(s_file, e->offset, s->blob, e->size) ||
                !parse(s->blob, e->size, &s->spr))
            {
                ESP_LOGW(TAG, "sprite '%s' is damaged", id);
                unload(i);
                return NULL;
            }
        }
        s->refs++;
        s->last_use = ++s_clock;
        return &s->spr;
    }
    ESP_LOGW(TAG, "sprite '%s' not in pack", id);
    return NULL;
}

void sprite_store_release(const pk_sprite_t *spr)
{
    if (spr == NULL)
        return;
    slot_t *s = (slot_t *)((const uint8_t *)spr - offsetof(slot_t, spr));
    if (s < s_slots || s >= s_slots + s_count || s->refs == 0)
        return;
    s->refs--;
    if (s->refs == 0)
        trim_cache(0);
}

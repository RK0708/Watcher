/* Copy of watcher-dungeon/main/battle_gfx.c: reads the type pictures that
 * watcher-dungeon writes to the storage partition. Keep the two in step. */
#include "battle_gfx.h"

#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"

#include "pk_types.h"

static const char *TAG = "battle_gfx";

/* Keep in step with tools/flash_app.ps1 and tools/gen_battle_images.ps1, and
 * with plakoro-hp's portrait pack limit (it must end below this offset). */
#define BATTLE_PACK_OFFSET 0x800000
#define BATTLE_PACK_MAX    0xF0000
#define PACK_VERSION       1

typedef struct
{
    char magic[4]; /* "PKBI" */
    uint32_t version;
    uint32_t count;
    uint32_t total;
} pack_hdr_t;

typedef struct
{
    uint16_t w, h;
    uint8_t format; /* 0 RGB565, 1 RGB565 + alpha */
    uint8_t pad[3];
    uint32_t offset;
    uint32_t size;
} pack_entry_t;

_Static_assert(sizeof(pack_hdr_t) == 16, "pack header layout");
_Static_assert(sizeof(pack_entry_t) == 16, "pack entry layout");

static const esp_partition_t *s_part;
static bool s_ok;
static pack_entry_t s_entries[BIMG_COUNT];
static lv_img_dsc_t s_imgs[BIMG_COUNT];
static bool s_failed[BIMG_COUNT];

bool bgfx_init(void)
{
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "storage");
    if (s_part == NULL || s_part->size < BATTLE_PACK_OFFSET + BATTLE_PACK_MAX)
    {
        ESP_LOGW(TAG, "no storage partition for the battle pictures");
        return false;
    }
    pack_hdr_t h;
    if (esp_partition_read(s_part, BATTLE_PACK_OFFSET, &h, sizeof(h)) != ESP_OK ||
        memcmp(h.magic, "PKBI", 4) != 0 || h.version != PACK_VERSION || h.count != BIMG_COUNT ||
        h.total > BATTLE_PACK_MAX ||
        esp_partition_read(s_part, BATTLE_PACK_OFFSET + sizeof(h), s_entries, sizeof(s_entries)) != ESP_OK)
    {
        ESP_LOGW(TAG, "no battle picture pack (run tools\\flash_app.ps1): text only");
        return false;
    }
    for (int i = 0; i < BIMG_COUNT; i++)
    {
        const pack_entry_t *e = &s_entries[i];
        uint32_t bpp = e->format ? 3 : 2;
        if (e->offset + e->size > h.total || e->size != (uint32_t)e->w * e->h * bpp)
        {
            ESP_LOGW(TAG, "battle picture %d damaged", i);
            s_failed[i] = true;
        }
    }
    s_ok = true;
    ESP_LOGI(TAG, "battle pictures: %u bytes", (unsigned)h.total);
    return true;
}

const lv_img_dsc_t *bgfx_get(int id)
{
    if (!s_ok || id < 0 || id >= BIMG_COUNT || s_failed[id])
        return NULL;
    lv_img_dsc_t *img = &s_imgs[id];
    if (img->data)
        return img;
    const pack_entry_t *e = &s_entries[id];
    uint8_t *buf = heap_caps_malloc(e->size, MALLOC_CAP_SPIRAM);
    if (buf == NULL || esp_partition_read(s_part, BATTLE_PACK_OFFSET + e->offset, buf, e->size) != ESP_OK)
    {
        ESP_LOGW(TAG, "could not load battle picture %d", id);
        heap_caps_free(buf);
        s_failed[id] = true;
        return NULL;
    }
    img->header.always_zero = 0;
    img->header.cf = e->format ? LV_IMG_CF_TRUE_COLOR_ALPHA : LV_IMG_CF_TRUE_COLOR;
    img->header.w = e->w;
    img->header.h = e->h;
    img->data_size = e->size;
    img->data = buf;
    return img;
}

const lv_img_dsc_t *bgfx_type(int type)
{
    if (type == PK_TYPE_COLORLESS)
        return bgfx_get(BIMG_TYPE_NONE);
    if (type < 0 || type > PK_TYPE_FLYING)
        return NULL;
    return bgfx_get(BIMG_TYPE_FIRST + type);
}

const lv_img_dsc_t *bgfx_face(int face)
{
    if (face < 0 || face >= PK_FACE_COUNT)
        return NULL;
    return bgfx_get(BIMG_FACE_FIRST + face);
}

/* ------------------------------------------------------------ scaled copies */

#define SCALED_MAX 48

typedef struct
{
    const lv_img_dsc_t *src;
    uint16_t size;
    lv_img_dsc_t dsc;
} scaled_t;

static scaled_t s_scaled[SCALED_MAX];
static int s_scaled_n;

const lv_img_dsc_t *bgfx_scaled(const lv_img_dsc_t *src, int size)
{
    if (src == NULL || size <= 0)
        return NULL;
    int sw = src->header.w, sh = src->header.h;
    if (sw <= size && sh <= size)
        return src;
    for (int i = 0; i < s_scaled_n; i++)
        if (s_scaled[i].src == src && s_scaled[i].size == size)
            return &s_scaled[i].dsc;
    if (s_scaled_n >= SCALED_MAX)
        return src;

    /* Fit in size x size, keeping the aspect. */
    int dw = sw >= sh ? size : (sw * size + sh / 2) / sh;
    int dh = sh >= sw ? size : (sh * size + sw / 2) / sw;
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    bool alpha = src->header.cf == LV_IMG_CF_TRUE_COLOR_ALPHA;
    int bpp = alpha ? 3 : 2;
    uint8_t *buf = heap_caps_malloc((size_t)dw * dh * bpp, MALLOC_CAP_SPIRAM);
    if (buf == NULL)
        return src;

    /* Area average, with colour weighted by alpha. */
    for (int y = 0; y < dh; y++)
    {
        int y0 = y * sh / dh, y1 = (y + 1) * sh / dh;
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < dw; x++)
        {
            int x0 = x * sw / dw, x1 = (x + 1) * sw / dw;
            if (x1 <= x0) x1 = x0 + 1;
            uint32_t r = 0, g = 0, b = 0, a = 0, n = 0;
            for (int yy = y0; yy < y1; yy++)
                for (int xx = x0; xx < x1; xx++)
                {
                    const uint8_t *p = src->data + ((size_t)yy * sw + xx) * bpp;
                    lv_color_t c;
                    memcpy(&c, p, 2);
                    uint32_t pa = alpha ? p[2] : 255;
                    uint32_t c32 = lv_color_to32(c);
                    r += ((c32 >> 16) & 0xFF) * pa;
                    g += ((c32 >> 8) & 0xFF) * pa;
                    b += (c32 & 0xFF) * pa;
                    a += pa;
                    n++;
                }
            lv_color_t out = a ? lv_color_make(r / a, g / a, b / a) : lv_color_black();
            uint8_t *d = buf + ((size_t)y * dw + x) * bpp;
            memcpy(d, &out, 2);
            if (alpha)
                d[2] = (uint8_t)(a / n);
        }
    }
    scaled_t *s = &s_scaled[s_scaled_n++];
    s->src = src;
    s->size = (uint16_t)size;
    s->dsc = *src;
    s->dsc.header.w = dw;
    s->dsc.header.h = dh;
    s->dsc.data = buf;
    s->dsc.data_size = (uint32_t)dw * dh * bpp;
    return &s->dsc;
}

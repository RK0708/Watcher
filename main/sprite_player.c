#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"

#include "sprite_player.h"
#include "sprite_store.h"

static const char *TAG = "sprite";

typedef struct
{
    const pk_sprite_t *spr;
    lv_img_dsc_t dsc;
    uint8_t *buf;          /* w * h * LV_IMG_PX_SIZE_ALPHA_BYTE */
    lv_color_t pal[256];
    uint16_t frame;
    lv_timer_t *timer;
    lv_obj_t *img;
} player_t;

static void decode_frame(player_t *p)
{
    const pk_sprite_t *s = p->spr;
    const uint8_t *src = s->data + s->frame_offsets[p->frame];
    const uint32_t n = (uint32_t)s->w * s->h;
    uint8_t *dst = p->buf;
    uint32_t k = 0;

    while (k < n)
    {
        uint8_t c = *src++;
        bool repeat = c >= 0x80;
        uint32_t cnt = repeat ? (uint32_t)(c - 0x80 + 2) : (uint32_t)(c + 1);
        for (uint32_t j = 0; j < cnt && k < n; j++, k++)
        {
            uint8_t v = repeat ? src[0] : src[j];
            lv_color_t col = p->pal[v];
            /* LV_IMG_CF_TRUE_COLOR_ALPHA, 16-bit colour: colour (2 bytes) + alpha */
            dst[0] = (uint8_t)(col.full & 0xFF);
            dst[1] = (uint8_t)(col.full >> 8);
            dst[2] = v ? 0xFF : 0x00;
            dst += 3;
        }
        src += repeat ? 1 : cnt;
    }
}

static void tick_cb(lv_timer_t *t)
{
    player_t *p = t->user_data;
    p->frame = (uint16_t)((p->frame + 1) % p->spr->frame_count);
    decode_frame(p);
    lv_obj_invalidate(p->img);
}

static void delete_cb(lv_event_t *e)
{
    player_t *p = lv_event_get_user_data(e);
    if (p->timer)
        lv_timer_del(p->timer);
    lv_img_cache_invalidate_src(&p->dsc);
    sprite_store_release(p->spr);
    heap_caps_free(p->buf);
    heap_caps_free(p);
}

lv_obj_t *sprite_player_create(lv_obj_t *parent, const pk_sprite_t *spr, lv_coord_t box)
{
    player_t *p = heap_caps_calloc(1, sizeof(player_t), MALLOC_CAP_SPIRAM);
    size_t size = (size_t)spr->w * spr->h * LV_IMG_PX_SIZE_ALPHA_BYTE;
    uint8_t *buf = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    if (p == NULL || buf == NULL)
    {
        ESP_LOGE(TAG, "out of memory (%u bytes)", (unsigned)size);
        heap_caps_free(p);
        heap_caps_free(buf);
        return NULL;
    }

    p->spr = spr;
    p->buf = buf;
    for (int i = 0; i < spr->palette_count && i < 256; i++)
    {
        const uint8_t *rgb = &spr->palette[i * 3];
        p->pal[i] = lv_color_make(rgb[0], rgb[1], rgb[2]);
    }

    p->dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    p->dsc.header.always_zero = 0;
    p->dsc.header.w = spr->w;
    p->dsc.header.h = spr->h;
    p->dsc.data_size = size;
    p->dsc.data = buf;
    decode_frame(p);

    p->img = lv_img_create(parent);
    lv_img_set_src(p->img, &p->dsc);
    lv_img_set_antialias(p->img, false);
    uint16_t m = LV_MAX(spr->w, spr->h);
    lv_img_set_zoom(p->img, (uint16_t)(LV_IMG_ZOOM_NONE * box / m));
    lv_obj_center(p->img);
    lv_obj_clear_flag(p->img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(p->img, p);
    lv_obj_add_event_cb(p->img, delete_cb, LV_EVENT_DELETE, p);

    uint32_t period = spr->fps ? 1000 / spr->fps : 66;
    p->timer = lv_timer_create(tick_cb, period, p);
    return p->img;
}

void sprite_player_set_paused(lv_obj_t *player, bool paused)
{
    if (player == NULL)
        return;
    player_t *p = lv_obj_get_user_data(player);
    if (paused)
        lv_timer_pause(p->timer);
    else
        lv_timer_resume(p->timer);
}

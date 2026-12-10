/*
 * PLAKORO HP tool UI for the SenseCAP Watcher (412x412 round display, LVGL 8).
 *
 * Views
 *   SELECT : pick a character (first form). Knob turn / swipe to browse,
 *            knob press / tap portrait to start.
 *   HP     : ring HP bar around the screen. Knob CCW +10, CW -10.
 *            Tap portrait (or press knob) on an evolvable character to open EVOLVE.
 *            Hold knob 2 s to go back to SELECT.
 *   EVOLVE : choose the previous or next form. Knob turn / swipe to choose,
 *            knob press / hold portrait 1 s to confirm,
 *            hold knob 2 s / tap empty area to cancel.
 *
 * All functions here run with the LVGL lock held (LVGL task or the input task).
 */
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "lvgl.h"

#include "battle_gfx.h"
#include "characters.h"
#include "fonts.h"
#include "sprite_player.h"
#include "sprite_store.h"
#include "ui.h"

static const char *TAG = "ui";

#define HP_BASE        120
#define HP_PER_STAGE   30
#define HP_STEP        10

#define SCREEN_SIZE    412
#define RING_WIDTH     22
#define ARC_RANGE      1000 /* arc resolution; value = hp * ARC_RANGE / max */
#define ARC_ANIM_MS    250

#define SWIPE_MIN_PX     50
#define TAP_MAX_MOVE_PX  15
#define EVOLVE_HOLD_MS   1000

#define COLOR_BG        0x000000
#define COLOR_RING_BG   0x2A2A2A
#define COLOR_HP_GREEN  0x2ECC40
#define COLOR_HP_ORANGE 0xFF8C1A
#define COLOR_HP_RED    0xFF3B30
#define COLOR_TEXT_DIM  0x9A9A9A

typedef enum
{
    VIEW_SELECT,
    VIEW_HP,
    VIEW_EVOLVE,
} view_t;

/* Game state */
static view_t s_view = VIEW_SELECT;
static int s_sel;   /* index shown in SELECT */
static int s_char;  /* character in play */
static int s_stage; /* current form index */
static int s_hp;

/* EVOLVE choices: target stages (previous and/or next form) */
static int s_evo_opts[2];
static int s_evo_count;
static int s_evo_idx;

/* Widgets of the current view */
static lv_obj_t *s_arc;
static lv_obj_t *s_hp_label;
static lv_obj_t *s_ko_label;
static lv_obj_t *s_portrait;
static lv_obj_t *s_sprite; /* sprite player inside the portrait, if any */

/* Touch tracking shared by all views (only one finger at a time) */
static struct
{
    lv_point_t start;
    uint32_t t0;
    bool moved;
    bool fired;
} s_touch;

static bool s_rebuild_pending;

static void rebuild_view(void);

/* ------------------------------------------------------------------ helpers */

static int hp_max(void)
{
    return HP_BASE + HP_PER_STAGE * s_stage;
}

static const pk_form_t *cur_form(void)
{
    return &pk_characters[s_char].forms[s_stage];
}

static bool cur_char_evolvable(void)
{
    return pk_characters[s_char].form_count > 1;
}

/* 51-100 % green, 21-50 % orange, 1-20 % red */
static lv_color_t hp_color(int hp, int max)
{
    if (hp * 100 > 50 * max)
        return lv_color_hex(COLOR_HP_GREEN);
    if (hp * 100 > 20 * max)
        return lv_color_hex(COLOR_HP_ORANGE);
    return lv_color_hex(COLOR_HP_RED);
}

static int utf8_char_len(unsigned char c)
{
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    return 4;
}

static void rebuild_async_cb(void *arg)
{
    s_rebuild_pending = false;
    rebuild_view();
}

/* Views are rebuilt asynchronously so an event handler never deletes its own object. */
static void go_view(view_t v)
{
    s_view = v;
    if (!s_rebuild_pending)
    {
        s_rebuild_pending = true;
        lv_async_call(rebuild_async_cb, NULL);
    }
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, lv_coord_t y, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(l, text);
    lv_obj_align(l, LV_ALIGN_CENTER, 0, y);
    return l;
}

/* Type picture (pk_type_t) size x size, or its name if the pictures are missing. */
static lv_obj_t *make_type_icon(lv_obj_t *parent, int type, int size)
{
    static const char *const names[PK_TYPE_COUNT] = { "草", "火", "水", "雷", "超", "鬥", "惡", "鋼", "龍", "飛", "無" };
    const lv_img_dsc_t *img = bgfx_type(type);
    if (img)
    {
        lv_obj_t *o = lv_img_create(parent);
        lv_img_set_src(o, bgfx_scaled(img, size));
        lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
        return o;
    }
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, &font_cjk_20, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_label_set_text(l, type >= 0 && type < PK_TYPE_COUNT ? names[type] : "?");
    return l;
}

/* Centred row of children, for "icon + text" lines. */
static lv_obj_t *make_row(lv_obj_t *parent, lv_coord_t y, lv_coord_t gap)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, gap, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(row, LV_ALIGN_CENTER, 0, y);
    return row;
}

/* [type] name */
static void make_name_row(lv_obj_t *parent, const pk_form_t *f, lv_coord_t y)
{
    lv_obj_t *row = make_row(parent, y, 8);
    make_type_icon(row, f->type, 32);
    lv_obj_t *l = lv_label_create(row);
    lv_obj_set_style_text_font(l, &font_cjk_30, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_label_set_text(l, f->name);
}

/* 弱點：[type] */
static void make_weakness_row(lv_obj_t *parent, const pk_form_t *f, lv_coord_t y)
{
    lv_obj_t *row = make_row(parent, y, 4);
    lv_obj_t *l = lv_label_create(row);
    lv_obj_set_style_text_font(l, &font_cjk_20, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(COLOR_TEXT_DIM), 0);
    lv_label_set_text(l, "弱點：");
    make_type_icon(row, f->weakness, 26);
}

/* Circular portrait. Plays the form's sprite if it is in the sprite store
 * (returned through *sprite_out), otherwise shows a coloured disc with the
 * first character of the name. */
static lv_obj_t *make_portrait(lv_obj_t *parent, const pk_form_t *f, lv_coord_t d, lv_coord_t y, lv_obj_t **sprite_out)
{
    const pk_sprite_t *spr = sprite_store_acquire(f->sprite_id);
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, d, d);
    lv_obj_align(o, LV_ALIGN_CENTER, 0, y);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_clip_corner(o, true, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(f->color), 0);
    lv_obj_set_style_bg_opa(o, spr ? LV_OPA_40 : LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(o, 3, 0);
    lv_obj_set_style_border_color(o, lv_color_white(), 0);
    lv_obj_set_style_border_opa(o, LV_OPA_50, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *sprite = NULL;
    if (spr)
    {
        /* The player owns the sprite reference from here on. */
        sprite = sprite_player_create(o, spr, d * 82 / 100); /* fits inside the circle */
        if (sprite == NULL)
        {
            sprite_store_release(spr);
            lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
        }
    }
    if (sprite_out)
        *sprite_out = sprite;

    if (sprite == NULL)
    {
        char first[5] = { 0 };
        int len = utf8_char_len((unsigned char)f->name[0]);
        memcpy(first, f->name, len);
        lv_obj_t *l = lv_label_create(o);
        lv_obj_set_style_text_font(l, d >= 140 ? &font_cjk_80 : &font_cjk_30, 0);
        lv_obj_set_style_text_color(l, lv_color_white(), 0);
        lv_label_set_text(l, first);
        lv_obj_center(l);
    }
    return o;
}

/* Clickable arrow at the left or right edge. */
static lv_obj_t *make_arrow(lv_obj_t *parent, bool right, lv_event_cb_t cb)
{
    lv_obj_t *btn = lv_obj_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_set_size(btn, 56, 96);
    lv_obj_align(btn, right ? LV_ALIGN_RIGHT_MID : LV_ALIGN_LEFT_MID, right ? -14 : 14, 0);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, (void *)(intptr_t)(right ? 1 : -1));

    lv_obj_t *l = lv_label_create(btn);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(COLOR_TEXT_DIM), 0);
    lv_label_set_text(l, right ? LV_SYMBOL_RIGHT : LV_SYMBOL_LEFT);
    lv_obj_center(l);
    return btn;
}

/* Full-screen transparent background that receives taps/swipes on empty space. */
static lv_obj_t *make_bg(lv_obj_t *scr, lv_event_cb_t cb)
{
    lv_obj_t *bg = lv_obj_create(scr);
    lv_obj_remove_style_all(bg);
    lv_obj_set_size(bg, SCREEN_SIZE, SCREEN_SIZE);
    lv_obj_center(bg);
    lv_obj_clear_flag(bg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(bg, LV_OBJ_FLAG_CLICKABLE);
    if (cb)
        lv_obj_add_event_cb(bg, cb, LV_EVENT_ALL, NULL);
    return bg;
}

static void touch_begin(void)
{
    lv_indev_get_point(lv_indev_get_act(), &s_touch.start);
    s_touch.t0 = lv_tick_get();
    s_touch.moved = false;
    s_touch.fired = false;
}

static lv_coord_t touch_dx(void)
{
    lv_point_t p;
    lv_indev_get_point(lv_indev_get_act(), &p);
    if (LV_ABS(p.x - s_touch.start.x) > TAP_MAX_MOVE_PX || LV_ABS(p.y - s_touch.start.y) > TAP_MAX_MOVE_PX)
        s_touch.moved = true;
    return p.x - s_touch.start.x;
}

/* -1 swipe right (previous), +1 swipe left (next), 0 none */
static int touch_swipe_dir(void)
{
    lv_coord_t dx = touch_dx();
    if (!s_touch.moved)
        return 0;
    if (dx <= -SWIPE_MIN_PX)
        return 1;
    if (dx >= SWIPE_MIN_PX)
        return -1;
    return 0;
}

/* ------------------------------------------------- home / shutdown overlay */
/*
 * On the SELECT view, holding the knob shows this overlay once the 2 s long
 * press fires. Releasing then returns to the launcher (home screen).
 * After SHUTDOWN_EXTRA_MS more (5 s in total) it switches to shutdown, and the
 * Watcher shuts down on release. Turning the knob cancels.
 * Shutting down on release (not while held) avoids the held knob keeping or
 * turning the power back on.
 */
#define SHUTDOWN_EXTRA_MS 3000

static lv_obj_t *s_off_overlay;
static lv_obj_t *s_off_title;
static lv_obj_t *s_off_count;
static lv_obj_t *s_off_hint;
static lv_timer_t *s_off_timer;
static uint32_t s_off_t0;
static bool s_off_ready;

static void shutdown_cancel(void)
{
    if (s_off_timer)
        lv_timer_del(s_off_timer);
    if (s_off_overlay)
        lv_obj_del(s_off_overlay);
    s_off_timer = NULL;
    s_off_overlay = s_off_title = s_off_count = s_off_hint = NULL;
    s_off_ready = false;
}

static void shutdown_tick_cb(lv_timer_t *t)
{
    uint32_t el = lv_tick_elaps(s_off_t0);
    if (el >= SHUTDOWN_EXTRA_MS)
    {
        s_off_ready = true;
        lv_label_set_text(s_off_title, "關機");
        lv_label_set_text(s_off_count, "0");
        lv_label_set_text(s_off_hint, "放開按鈕即關機");
        lv_obj_set_style_text_color(s_off_hint, lv_color_hex(COLOR_HP_RED), 0);
        lv_timer_del(s_off_timer);
        s_off_timer = NULL;
        return;
    }
    char buf[4];
    snprintf(buf, sizeof(buf), "%d", (int)((SHUTDOWN_EXTRA_MS - el + 999) / 1000));
    lv_label_set_text(s_off_count, buf);
}

static void shutdown_start(void)
{
    shutdown_cancel();
    s_off_overlay = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_off_overlay);
    lv_obj_set_size(s_off_overlay, SCREEN_SIZE, SCREEN_SIZE);
    lv_obj_center(s_off_overlay);
    lv_obj_set_style_bg_color(s_off_overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_off_overlay, LV_OPA_90, 0);
    lv_obj_add_flag(s_off_overlay, LV_OBJ_FLAG_CLICKABLE); /* block touches below */

    s_off_title = make_label(s_off_overlay, &font_cjk_30, lv_color_white(), -60, "放開回主畫面");
    s_off_count = make_label(s_off_overlay, &lv_font_montserrat_48, lv_color_white(), 0, "3");
    s_off_hint = make_label(s_off_overlay, &font_cjk_20, lv_color_hex(COLOR_TEXT_DIM), 60, "繼續按住關機，轉動取消");

    s_off_t0 = lv_tick_get();
    s_off_ready = false;
    s_off_timer = lv_timer_create(shutdown_tick_cb, 100, NULL);
}

/* ------------------------------------------------------------- SELECT view */

static void select_step(int dir)
{
    int n = (int)pk_character_count;
    s_sel = (s_sel + dir + n) % n;
    go_view(VIEW_SELECT);
}

static void select_confirm(void)
{
    s_char = s_sel;
    s_stage = 0;
    s_hp = hp_max();
    ESP_LOGI(TAG, "start: %s, HP %d", cur_form()->name, s_hp);
    go_view(VIEW_HP);
}

static void select_arrow_cb(lv_event_t *e)
{
    select_step((int)(intptr_t)lv_event_get_user_data(e));
}

/* Used for both the background and the portrait (user_data = 1 for portrait). */
static void select_touch_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    bool on_portrait = lv_event_get_user_data(e) != NULL;

    if (code == LV_EVENT_PRESSED)
        touch_begin();
    else if (code == LV_EVENT_PRESSING)
        touch_dx();
    else if (code == LV_EVENT_RELEASED)
    {
        int dir = touch_swipe_dir();
        if (dir != 0)
            select_step(dir);
        else if (!s_touch.moved && on_portrait)
            select_confirm();
    }
}

static void build_select(lv_obj_t *scr)
{
    const pk_form_t *f = &pk_characters[s_sel].forms[0];

    make_bg(scr, select_touch_cb);
    make_label(scr, &font_cjk_30, lv_color_white(), -150, "選擇角色");

    lv_obj_t *p = make_portrait(scr, f, 180, -15, NULL);
    lv_obj_add_event_cb(p, select_touch_cb, LV_EVENT_ALL, (void *)1);

    make_name_row(scr, f, 105);

    char buf[16];
    snprintf(buf, sizeof(buf), "%d / %d", s_sel + 1, (int)pk_character_count);
    make_label(scr, &lv_font_montserrat_20, lv_color_hex(COLOR_TEXT_DIM), 140, buf);
    make_label(scr, &font_cjk_20, lv_color_hex(COLOR_TEXT_DIM), 170, "按下確認 · 長按關機");

    make_arrow(scr, false, select_arrow_cb);
    make_arrow(scr, true, select_arrow_cb);
}

/* ----------------------------------------------------------------- HP view */

static void arc_anim_cb(void *obj, int32_t v)
{
    lv_arc_set_value(obj, (int16_t)v);
}

static void hp_refresh(bool animate)
{
    int max = hp_max();
    int target = s_hp * ARC_RANGE / max;

    char buf[8];
    snprintf(buf, sizeof(buf), "%d", s_hp);
    lv_label_set_text(s_hp_label, buf);

    lv_obj_set_style_arc_color(s_arc, hp_color(s_hp, max), LV_PART_INDICATOR);

    bool ko = s_hp == 0;
    if (ko)
        lv_obj_clear_flag(s_ko_label, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(s_ko_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_opa(s_portrait, ko ? LV_OPA_30 : LV_OPA_COVER, 0);
    sprite_player_set_paused(s_sprite, ko);
    lv_obj_set_style_text_color(s_hp_label, ko ? lv_color_hex(COLOR_HP_RED) : lv_color_white(), 0);

    lv_anim_del(s_arc, arc_anim_cb);
    if (!animate)
    {
        lv_arc_set_value(s_arc, (int16_t)target);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_arc);
    lv_anim_set_exec_cb(&a, arc_anim_cb);
    lv_anim_set_values(&a, lv_arc_get_value(s_arc), target);
    lv_anim_set_time(&a, ARC_ANIM_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}

static void hp_change(int delta)
{
    int v = s_hp + delta;
    if (v < 0) v = 0;
    if (v > hp_max()) v = hp_max();
    if (v == s_hp)
        return;
    s_hp = v;
    ESP_LOGI(TAG, "HP %d / %d", s_hp, hp_max());
    hp_refresh(true);
}

static void evolve_open(void)
{
    if (!cur_char_evolvable())
        return;
    s_evo_count = 0;
    if (s_stage > 0)
        s_evo_opts[s_evo_count++] = s_stage - 1;
    if (s_stage < pk_characters[s_char].form_count - 1)
        s_evo_opts[s_evo_count++] = s_stage + 1;
    /* Default to evolving forward when possible */
    s_evo_idx = s_evo_count - 1;
    go_view(VIEW_EVOLVE);
}

static void hp_portrait_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED)
        touch_begin();
    else if (code == LV_EVENT_PRESSING)
        touch_dx();
    else if (code == LV_EVENT_RELEASED && !s_touch.moved)
        evolve_open();
}

static void build_hp(lv_obj_t *scr)
{
    const pk_form_t *f = cur_form();

    make_bg(scr, NULL);

    s_arc = lv_arc_create(scr);
    lv_obj_set_size(s_arc, SCREEN_SIZE, SCREEN_SIZE);
    lv_obj_center(s_arc);
    lv_obj_remove_style(s_arc, NULL, LV_PART_KNOB);
    lv_obj_clear_flag(s_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_pad_all(s_arc, 0, 0);
    lv_arc_set_rotation(s_arc, 270); /* 0 deg = 12 o'clock, fills clockwise */
    lv_arc_set_bg_angles(s_arc, 0, 360);
    lv_arc_set_mode(s_arc, LV_ARC_MODE_NORMAL);
    lv_arc_set_range(s_arc, 0, ARC_RANGE);
    lv_obj_set_style_arc_width(s_arc, RING_WIDTH, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arc, RING_WIDTH, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_arc, lv_color_hex(COLOR_RING_BG), LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(s_arc, false, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(s_arc, false, LV_PART_INDICATOR);

    if (cur_char_evolvable())
        make_label(scr, &font_cjk_20, lv_color_hex(COLOR_TEXT_DIM), -150, "點立繪進化");

    s_portrait = make_portrait(scr, f, 150, -55, &s_sprite);
    lv_obj_add_event_cb(s_portrait, hp_portrait_cb, LV_EVENT_ALL, NULL);

    s_ko_label = make_label(scr, &lv_font_montserrat_48, lv_color_hex(COLOR_HP_RED), -55, "KO");

    make_name_row(scr, f, 45);
    make_weakness_row(scr, f, 84);
    s_hp_label = make_label(scr, &lv_font_montserrat_48, lv_color_white(), 130, "");

    hp_refresh(false);
}

/* ------------------------------------------------------------- EVOLVE view */

static void evolve_step(int dir)
{
    if (s_evo_count < 2)
        return;
    s_evo_idx = (s_evo_idx + dir + s_evo_count) % s_evo_count;
    go_view(VIEW_EVOLVE);
}

static void evolve_confirm(void)
{
    int target = s_evo_opts[s_evo_idx];
    if (target > s_stage)
    {
        s_hp += HP_PER_STAGE; /* max also rises by HP_PER_STAGE */
    }
    else
    {
        s_hp -= HP_PER_STAGE;
        if (s_hp < 0)
            s_hp = 0;
    }
    s_stage = target;
    ESP_LOGI(TAG, "form -> %s, HP %d / %d", cur_form()->name, s_hp, hp_max());
    go_view(VIEW_HP);
}

static void evolve_cancel(void)
{
    go_view(VIEW_HP);
}

static void evolve_arrow_cb(lv_event_t *e)
{
    evolve_step((int)(intptr_t)lv_event_get_user_data(e));
}

/* Background: swipe to choose, tap to cancel. */
static void evolve_bg_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED)
        touch_begin();
    else if (code == LV_EVENT_PRESSING)
        touch_dx();
    else if (code == LV_EVENT_RELEASED)
    {
        int dir = touch_swipe_dir();
        if (dir != 0)
            evolve_step(dir);
        else if (!s_touch.moved)
            evolve_cancel();
    }
}

/* Portrait: swipe to choose, hold 1 s without moving to confirm. */
static void evolve_portrait_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *obj = lv_event_get_target(e);
    if (code == LV_EVENT_PRESSED)
    {
        touch_begin();
        lv_obj_set_style_border_opa(obj, LV_OPA_COVER, 0);
    }
    else if (code == LV_EVENT_PRESSING)
    {
        touch_dx();
        if (!s_touch.moved && !s_touch.fired && lv_tick_elaps(s_touch.t0) >= EVOLVE_HOLD_MS)
        {
            s_touch.fired = true;
            /* The finger is still down: don't let it press the next view. */
            lv_indev_wait_release(lv_indev_get_act());
            evolve_confirm();
        }
    }
    else if (code == LV_EVENT_RELEASED)
    {
        lv_obj_set_style_border_opa(obj, LV_OPA_50, 0);
        if (!s_touch.fired)
        {
            int dir = touch_swipe_dir();
            if (dir != 0)
                evolve_step(dir);
        }
    }
}

static void build_evolve(lv_obj_t *scr)
{
    int target = s_evo_opts[s_evo_idx];
    bool forward = target > s_stage;
    const pk_form_t *f = &pk_characters[s_char].forms[target];

    make_bg(scr, evolve_bg_cb);

    make_label(scr, &font_cjk_30, lv_color_hex(forward ? COLOR_HP_GREEN : COLOR_HP_ORANGE), -150, forward ? "進化" : "退回");

    lv_obj_t *p = make_portrait(scr, f, 170, -25, NULL);
    lv_obj_add_event_cb(p, evolve_portrait_cb, LV_EVENT_ALL, NULL);

    make_name_row(scr, f, 85);

    char buf[32];
    snprintf(buf, sizeof(buf), "HP上限 %d", HP_BASE + HP_PER_STAGE * target);
    make_label(scr, &font_cjk_20, lv_color_hex(COLOR_TEXT_DIM), 125, buf);
    make_label(scr, &font_cjk_20, lv_color_hex(COLOR_TEXT_DIM), 160, "長按確認");

    if (s_evo_count > 1)
    {
        make_arrow(scr, false, evolve_arrow_cb);
        make_arrow(scr, true, evolve_arrow_cb);
    }
}

/* ------------------------------------------------------------------ public */

static void rebuild_view(void)
{
    lv_obj_t *scr = lv_scr_act();
    lv_obj_clean(scr);
    s_arc = s_hp_label = s_ko_label = s_portrait = s_sprite = NULL;

    switch (s_view)
    {
    case VIEW_SELECT:
        build_select(scr);
        break;
    case VIEW_HP:
        build_hp(scr);
        break;
    case VIEW_EVOLVE:
        build_evolve(scr);
        break;
    }
}

void ui_init(void)
{
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(COLOR_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    s_view = VIEW_SELECT;
    s_sel = 0;
    rebuild_view();
}

void ui_handle_input(ui_input_t in)
{
    /* Knob released with the overlay shown: shut down or go home. */
    if (in == UI_IN_UP)
    {
        if (s_off_ready)
            app_shutdown();
        else if (s_off_overlay)
            app_go_home();
        return;
    }
    if (s_off_overlay)
    {
        if (in == UI_IN_CW || in == UI_IN_CCW)
            shutdown_cancel();
        return;
    }

    /* The HP handlers touch widgets directly; ignore input until that view exists.
     * SELECT/EVOLVE handlers only change state and schedule a rebuild. */
    if (s_rebuild_pending && s_view == VIEW_HP)
        return;

    switch (s_view)
    {
    case VIEW_SELECT:
        if (in == UI_IN_CW)
            select_step(1);
        else if (in == UI_IN_CCW)
            select_step(-1);
        else if (in == UI_IN_CLICK)
            select_confirm();
        else if (in == UI_IN_LONG)
            shutdown_start();
        break;

    case VIEW_HP:
        if (in == UI_IN_CCW)
            hp_change(HP_STEP);
        else if (in == UI_IN_CW)
            hp_change(-HP_STEP);
        else if (in == UI_IN_CLICK)
            evolve_open();
        else if (in == UI_IN_LONG)
        {
            s_sel = s_char;
            go_view(VIEW_SELECT);
        }
        break;

    case VIEW_EVOLVE:
        if (in == UI_IN_CW)
            evolve_step(1);
        else if (in == UI_IN_CCW)
            evolve_step(-1);
        else if (in == UI_IN_CLICK)
            evolve_confirm();
        else if (in == UI_IN_LONG)
            evolve_cancel();
        break;
    }
}

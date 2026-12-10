#pragma once

#include <stdbool.h>

#include "lvgl.h"

#include "battle_images.h"

/*
 * Battle pictures (type chips, die faces, result banners, background) live in
 * the "storage" partition, in the pack made by tools/gen_battle_images.ps1
 * and written by tools/flash_app.ps1 at BATTLE_PACK_OFFSET. plakoro-hp's
 * portrait pack uses the space below that offset.
 *
 * A picture is read into PSRAM the first time it is asked for and kept
 * there (the whole pack is about 0.75 MB).
 */

/* Reads the pack's index. Returns false (and logs why) if it is missing;
 * bgfx_get() then returns NULL and the screens show text instead. */
bool bgfx_init(void);

/* The picture as an LVGL image source, or NULL. id: BIMG_*. */
const lv_img_dsc_t *bgfx_get(int id);

/* Energy chip of a pk_type_t (COLORLESS: the plain chip). */
const lv_img_dsc_t *bgfx_type(int type);
/* Character die face, pk_face_t. */
const lv_img_dsc_t *bgfx_face(int face);

/* A copy of src shrunk (area average) to fit in size x size, made once and
 * kept; src itself if it already fits. LVGL's zoom draws small pictures
 * badly, so screens use this instead. */
const lv_img_dsc_t *bgfx_scaled(const lv_img_dsc_t *src, int size);

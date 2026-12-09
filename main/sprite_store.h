#pragma once

#include <stdbool.h>
#include "sprite.h"

/*
 * Portrait sprites live in the "storage" flash partition as one pack
 * (build/sprites.bin, made by tools/pack_sprites.py and written by
 * tools/flash_app.ps1), not in the app image.
 *
 * The partition sits above the first 16 MB of flash, which the ESP32-S3 cache
 * cannot map on this board, so a sprite is read into PSRAM when it is first
 * needed. Recently released sprites stay cached up to a byte budget.
 */

/* Reads the pack's index. Returns false (and logs why) if the partition holds
 * no valid pack; sprite_store_acquire() then returns NULL and portraits fall
 * back to the coloured placeholder. */
bool sprite_store_init(void);

/* Loads (or reuses) the sprite with the given id, the file name of its .spr
 * without extension. Returns NULL if it is missing or damaged. Every
 * successful call must be balanced by sprite_store_release(). */
const pk_sprite_t *sprite_store_acquire(const char *id);
void sprite_store_release(const pk_sprite_t *spr);

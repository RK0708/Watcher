#pragma once

#include <stdbool.h>
#include "sprite.h"

/*
 * Portrait sprites live on the memory card as one pack, WATCHER/SPRITES.BIN
 * (plakoro-hp's build/sprites.bin, made by tools/pack_sprites.py and copied
 * to the card with a card reader, tools/copy_to_card.ps1; see sd_assets.h),
 * not in the app image. A sprite is read into PSRAM when it is first needed;
 * recently released sprites stay cached up to a byte budget.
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

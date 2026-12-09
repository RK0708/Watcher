#pragma once

#include <stdbool.h>
#include "lvgl.h"
#include "sprite.h"

/* Creates an image that plays the sprite in a loop, scaled (nearest neighbour)
 * to fit a box x box square and centred in the parent. Frees itself when deleted.
 * On success the player takes over the caller's sprite_store reference and
 * releases it when deleted; on failure (NULL) the caller still holds it. */
lv_obj_t *sprite_player_create(lv_obj_t *parent, const pk_sprite_t *spr, lv_coord_t box);

void sprite_player_set_paused(lv_obj_t *player, bool paused);

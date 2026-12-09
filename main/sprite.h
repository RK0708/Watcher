#pragma once

#include <stdint.h>

/*
 * Animated portrait produced by tools/gen_sprite.ps1.
 *
 * palette: palette_count RGB888 triplets, index 0 = transparent.
 * data:    one run-length encoded stream of palette indices per frame,
 *          starting at frame_offsets[i]. Control byte n:
 *            n <  0x80: (n + 1) literal indices follow
 *            n >= 0x80: the next index repeats (n - 0x80 + 2) times
 */
typedef struct
{
    uint16_t w;
    uint16_t h;
    uint16_t frame_count;
    uint8_t fps;
    uint16_t palette_count;
    const uint8_t *palette;
    const uint32_t *frame_offsets;
    const uint8_t *data;
} pk_sprite_t;

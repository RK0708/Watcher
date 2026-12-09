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
 *
 * Stored as a .spr file (assets/sprites/bin/<id>.spr), little-endian:
 *    0  char[4] "PKS1"
 *    4  u16 w, u16 h, u16 frame_count
 *   10  u8  fps, u8 0
 *   12  u16 palette_count, u16 0
 *   16  u32 data size
 *   20  palette (palette_count * 3 bytes, zero-padded to a multiple of 4)
 *   ..  u32 frame_offsets[frame_count]
 *   ..  data
 * All .spr files are packed into the "storage" partition (sprite_store.h);
 * the pointers below point into a copy of the .spr loaded into PSRAM.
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

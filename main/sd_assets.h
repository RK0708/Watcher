#pragma once

/*
 * Picture packs on the memory card. Identical in plakoro-hp and
 * watcher-dungeon: keep the two copies in step.
 *
 * The packs live only on the card, in /sdcard/WATCHER/ (FAT 8.3 names):
 *   SPRITES.BIN  portraits, built by plakoro-hp (build\sprites.bin)
 *   BATTLE.BIN   battle pictures, built by watcher-dungeon
 *                (assets\battle_pack.bin)
 *   OBJECTS.BIN  watcher-dungeon's maze / menu pictures
 *                (assets\objects_pack.bin, tools\gen_objects.ps1)
 *   FONTS.BIN    watcher-dungeon's Chinese font pixels
 *                (assets\fonts_pack.bin, tools\gen_fonts.ps1)
 *   TEXTURES.BIN watcher-dungeon's maze floor / wall textures
 *                (assets\textures_pack.bin, tools\gen_textures.ps1)
 *   MOVEFX.BIN   watcher-dungeon's move animations recorded from VG
 *                (assets\movefx_pack.bin, tools\record_move_fx.ps1)
 *   INTRO.BIN    watcher-dungeon's animation after the loading screen
 *                (assets\intro_pack.bin, tools\make_intro.ps1)
 * They are copied there with a card reader (tools\copy_to_card.ps1); the
 * firmware never writes them, so their size is limited only by the card.
 * (Until 2026-12-11 the packs were flashed into the "storage" partition and
 * copied to the card at start-up; that partition is no longer used.)
 * Without a card or a file there are no pictures of that kind.
 */

#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>

typedef enum
{
    SD_PACK_SPRITES, /* plakoro-hp portraits: SPRITES.BIN */
    SD_PACK_BATTLE,  /* watcher-dungeon battle pictures: BATTLE.BIN */
    SD_PACK_OBJECTS, /* watcher-dungeon maze / menu pictures: OBJECTS.BIN */
    SD_PACK_FONTS,   /* watcher-dungeon font pixels: FONTS.BIN */
    SD_PACK_TEXTURES, /* watcher-dungeon maze textures: TEXTURES.BIN */
    SD_PACK_MOVEFX,   /* watcher-dungeon move animations: MOVEFX.BIN */
    SD_PACK_INTRO,    /* watcher-dungeon animation after loading: INTRO.BIN */
    SD_PACK_COUNT,
} sd_pack_t;

/* After bsp_lvgl_init(): mounts the card and logs which packs are on it.
 * Call before sprite_store_init() and bgfx_init(). */
void sd_assets_start(void);

/* Mounts the card at /sdcard. False if there is no card or it cannot be read. */
bool sd_assets_mount(void);

/* Opens a pack on the card for reading; NULL if the card or file is missing. */
FILE *sd_assets_open(sd_pack_t pack);

/* Reads n bytes at offset off of an open pack. */
bool sd_assets_read(FILE *f, uint32_t off, void *buf, uint32_t n);

/* Called with each piece sd_assets_load() reads (its size in bytes), when
 * set: the start-up loading screen counts them. NULL: nothing is called. */
extern void (*sd_assets_progress)(uint32_t n);

/* Reads a whole pack into PSRAM (kept for good). NULL (and logs why) if the
 * card or file is missing or unreadable, or it does not start with magic
 * (4 bytes). *size gets its size. */
uint8_t *sd_assets_load(sd_pack_t pack, const char *magic, uint32_t *size);

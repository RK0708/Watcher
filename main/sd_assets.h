#pragma once

/*
 * Picture packs on the memory card. Identical in plakoro-hp and
 * watcher-dungeon: keep the two copies in step.
 *
 * tools/flash_app.ps1 still writes the packs into the "storage" partition
 * (plakoro-hp: portrait pack at 0; watcher-dungeon: battle picture pack at
 * 0x800000). At start-up sd_assets_sync() copies every pack whose copy on
 * the card differs (CRC-32) to /sdcard/WATCHER/, and the apps then read
 * pictures only from the card. Without a card there are no pictures.
 *
 * Call sd_assets_start() (or sd_assets_mount() and sd_assets_sync()) from a
 * task whose stack is in internal RAM (app_main): the sync reads the flash.
 */

#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>

typedef enum
{
    SD_PACK_SPRITES, /* plakoro-hp portraits: SPRITES.BIN */
    SD_PACK_BATTLE,  /* watcher-dungeon battle pictures: BATTLE.BIN */
    SD_PACK_COUNT,
} sd_pack_t;

/* After bsp_lvgl_init(): mounts the card and, if a pack needs copying, shows
 * the progress on screen while copying it. Call before sprite_store_init()
 * and bgfx_init(). */
void sd_assets_start(void);

/* Mounts the card at /sdcard. False if there is no card or it cannot be read. */
bool sd_assets_mount(void);

/* Number of packs whose copy on the card is missing or out of date. */
int sd_assets_pending(void);

/* Copies the pending packs; progress(0..100) is called along the way (may be
 * NULL). */
void sd_assets_sync(void (*progress)(int percent));

/* Opens a pack on the card for reading; NULL if the card or file is missing. */
FILE *sd_assets_open(sd_pack_t pack);

/* Reads n bytes at offset off of an open pack. */
bool sd_assets_read(FILE *f, uint32_t off, void *buf, uint32_t n);

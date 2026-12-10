#pragma once

/* Types and die faces, in the order of watcher-dungeon's battle data
 * (main/battle_data.h there) and of its picture pack (battle_images.h). */
typedef enum {
    PK_TYPE_GRASS,     /* 草 */
    PK_TYPE_FIRE,      /* 火 */
    PK_TYPE_WATER,     /* 水 */
    PK_TYPE_ELECTRIC,  /* 雷 */
    PK_TYPE_PSYCHIC,   /* 超 */
    PK_TYPE_FIGHTING,  /* 鬥 */
    PK_TYPE_DARK,      /* 惡 */
    PK_TYPE_STEEL,     /* 鋼 */
    PK_TYPE_DRAGON,    /* 龍 */
    PK_TYPE_FLYING,    /* 飛 */
    PK_TYPE_COLORLESS, /* 無 */
    PK_TYPE_COUNT,
} pk_type_t;

#define PK_FACE_COUNT 6

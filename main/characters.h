#pragma once

#include <stddef.h>
#include <stdint.h>
#include "sprite.h"
#include "pk_types.h"

#define PK_MAX_FORMS 3

/* One form (evolution stage) of a character. */
typedef struct
{
    const char *name;           /* Display name (UTF-8) */
    uint32_t color;             /* Portrait background colour, 0xRRGGBB */
    const char *sprite_id;      /* Portrait id in the sprite store, or NULL for the placeholder */
    uint8_t type;               /* pk_type_t */
    uint8_t weakness;           /* pk_type_t */
} pk_form_t;

/* A character and its single evolution line: forms[0] -> forms[1] -> forms[2]. */
typedef struct
{
    pk_form_t forms[PK_MAX_FORMS];
    uint8_t form_count;
} pk_character_t;

extern const pk_character_t pk_characters[];
extern const size_t pk_character_count;

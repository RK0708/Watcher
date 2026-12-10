#pragma once

/*
 * Basic PLAKORO rule helpers on top of the generated battle data
 * (battle_data.h, tools/gen_battle_data.py). The rules follow the VG project.
 */
#include "battle_data.h"

/* Energy die faces, in the order the VG die editor lists them. */
typedef enum {
    PK_EFACE_MALE,      /* fixed face, 1 icon */
    PK_EFACE_FEMALE,    /* fixed face, 1 icon */
    PK_EFACE_SINGLE_0,  /* single-chip slot, 1 icon */
    PK_EFACE_SINGLE_1,
    PK_EFACE_DUAL_0,    /* dual-chip slot, 2 icons */
    PK_EFACE_DUAL_1,
    PK_EFACE_COUNT,
} pk_energy_face_t;

/* Display name of a type. 格 is shown as 鬥 and 飛 as 空, like VG. */
const char *pk_type_name(pk_type_t type);

/* Name of a character die face (站立, 倒立, ...). */
const char *pk_face_name(pk_face_t face);

/*
 * Energy icons on one face of an energy die. Writes 1 or 2 types to out and
 * returns how many (0 for an invalid face).
 */
int pk_energy_face_icons(const pk_energy_die_t *die, pk_energy_face_t face, pk_type_t out[2]);

/* Adds the icons of a rolled face to per-type counts (counts[PK_TYPE_COUNT]). */
void pk_energy_add_face(const pk_energy_die_t *die, pk_energy_face_t face, uint8_t counts[PK_TYPE_COUNT]);

/*
 * Whether the rolled energy (icon counts per type) pays for the move.
 * Typed icons must match; 無 (COLORLESS) icons take any energy left over.
 * Moves without a cost (進化機會!) always succeed.
 */
bool pk_energy_cost_met(const pk_move_t *move, const uint8_t counts[PK_TYPE_COUNT]);

/*
 * Weakness bonus for a move hitting defender: PK_WEAKNESS_BONUS when the move
 * type is the defender's weakness, else 0. Applied once to the combined move
 * and character-die damage; ignore_weakness skips it.
 */
int pk_weakness_bonus(const pk_move_t *move, const pk_battle_character_t *defender, bool ignore_weakness);

/* Character by name (aliases such as 列空坐 / 烈空座 accepted) or portrait id; NULL if unknown. */
const pk_battle_character_t *pk_find_character(const char *name);
const pk_battle_character_t *pk_find_character_by_sprite(const char *sprite_id);

/* Move by id (e.g. "st01-01-05"); NULL if unknown. */
const pk_move_t *pk_find_move(const char *id);

/*
 * Evolution line containing character (by pointer). Returns NULL if the
 * character is in none; otherwise sets *stage_out (if not NULL) to its stage.
 */
const pk_evo_set_t *pk_find_evo_set(const pk_battle_character_t *character, int *stage_out);

/* Index of a character in pk_battle_characters. */
static inline size_t pk_character_index(const pk_battle_character_t *c)
{
    return (size_t)(c - pk_battle_characters);
}

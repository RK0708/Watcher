#include "battle_rules.h"

#include <string.h>

static const char *const TYPE_NAMES[PK_TYPE_COUNT] = {
    [PK_TYPE_GRASS] = "草",   [PK_TYPE_FIRE] = "火",    [PK_TYPE_WATER] = "水",
    [PK_TYPE_ELECTRIC] = "雷", [PK_TYPE_PSYCHIC] = "超", [PK_TYPE_FIGHTING] = "鬥",
    [PK_TYPE_DARK] = "惡",    [PK_TYPE_STEEL] = "鋼",   [PK_TYPE_DRAGON] = "龍",
    [PK_TYPE_FLYING] = "空",  [PK_TYPE_COLORLESS] = "無",
};

static const char *const FACE_NAMES[PK_FACE_COUNT] = {
    [PK_FACE_STANDING] = "站立", [PK_FACE_UPSIDE_DOWN] = "倒立", [PK_FACE_SUPINE] = "仰躺",
    [PK_FACE_PRONE] = "趴臥",    [PK_FACE_LYING_LEFT] = "橫躺左", [PK_FACE_LYING_RIGHT] = "橫躺右",
};

const char *pk_type_name(pk_type_t type)
{
    if (type == PK_TYPE_EVOLUTION)
        return "進化";
    return (unsigned)type < PK_TYPE_COUNT ? TYPE_NAMES[type] : "";
}

const char *pk_face_name(pk_face_t face)
{
    return (unsigned)face < PK_FACE_COUNT ? FACE_NAMES[face] : "";
}

int pk_energy_face_icons(const pk_energy_die_t *die, pk_energy_face_t face, pk_type_t out[2])
{
    switch (face) {
    case PK_EFACE_MALE:     out[0] = (pk_type_t)die->male; return 1;
    case PK_EFACE_FEMALE:   out[0] = (pk_type_t)die->female; return 1;
    case PK_EFACE_SINGLE_0: out[0] = (pk_type_t)die->single[0]; return 1;
    case PK_EFACE_SINGLE_1: out[0] = (pk_type_t)die->single[1]; return 1;
    case PK_EFACE_DUAL_0:
    case PK_EFACE_DUAL_1: {
        const uint8_t *d = die->dual[face - PK_EFACE_DUAL_0];
        out[0] = (pk_type_t)d[0];
        out[1] = (pk_type_t)d[1];
        return 2;
    }
    default:
        return 0;
    }
}

void pk_energy_add_face(const pk_energy_die_t *die, pk_energy_face_t face, uint8_t counts[PK_TYPE_COUNT])
{
    pk_type_t icons[2];
    int n = pk_energy_face_icons(die, face, icons);
    for (int i = 0; i < n; i++)
        if ((unsigned)icons[i] < PK_TYPE_COUNT)
            counts[icons[i]]++;
}

bool pk_energy_cost_met(const pk_move_t *move, const uint8_t counts[PK_TYPE_COUNT])
{
    uint8_t need[PK_TYPE_COUNT] = { 0 };
    for (int i = 0; i < move->cost_count; i++)
        if (move->cost[i] < PK_TYPE_COUNT)
            need[move->cost[i]]++;

    /* Typed icons first; whatever is left over pays for 無. */
    unsigned spare = 0;
    for (int t = 0; t < PK_TYPE_COUNT; t++) {
        if (t == PK_TYPE_COLORLESS) {
            spare += counts[t];          /* a rolled 無 icon (if any) is just spare energy */
            continue;
        }
        if (counts[t] < need[t])
            return false;
        spare += counts[t] - need[t];
    }
    return spare >= need[PK_TYPE_COLORLESS];
}

int pk_weakness_bonus(const pk_move_t *move, const pk_battle_character_t *defender, bool ignore_weakness)
{
    if (ignore_weakness || !defender || move->type >= PK_TYPE_COUNT)
        return 0;
    return move->type == defender->weakness ? PK_WEAKNESS_BONUS : 0;
}

static const char *resolve_alias(const char *name)
{
    for (size_t i = 0; i < pk_name_alias_count; i++)
        if (strcmp(pk_name_aliases[i].alias, name) == 0)
            return pk_name_aliases[i].name;
    return name;
}

const pk_battle_character_t *pk_find_character(const char *name)
{
    if (!name)
        return NULL;
    name = resolve_alias(name);
    for (size_t i = 0; i < pk_battle_character_count; i++)
        if (strcmp(pk_battle_characters[i].name, name) == 0)
            return &pk_battle_characters[i];
    return NULL;
}

const pk_battle_character_t *pk_find_character_by_sprite(const char *sprite_id)
{
    if (!sprite_id)
        return NULL;
    for (size_t i = 0; i < pk_battle_character_count; i++)
        if (strcmp(pk_battle_characters[i].sprite_id, sprite_id) == 0)
            return &pk_battle_characters[i];
    return NULL;
}

const pk_move_t *pk_find_move(const char *id)
{
    if (!id)
        return NULL;
    for (size_t i = 0; i < pk_move_count; i++)
        if (strcmp(pk_moves[i].id, id) == 0)
            return &pk_moves[i];
    return NULL;
}

const pk_evo_set_t *pk_find_evo_set(const pk_battle_character_t *character, int *stage_out)
{
    if (!character)
        return NULL;
    size_t idx = pk_character_index(character);
    for (size_t s = 0; s < pk_evo_set_count; s++)
        for (int g = 0; g < pk_evo_sets[s].stage_count; g++)
            if (pk_evo_sets[s].stages[g].character == idx) {
                if (stage_out)
                    *stage_out = g;
                return &pk_evo_sets[s];
            }
    return NULL;
}

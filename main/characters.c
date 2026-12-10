#include "characters.h"

/*
 * Character list.
 *
 * Animated portraits: convert a sprite sheet with tools/gen_sprite.ps1
 * (it writes assets/sprites/bin/<id>.spr, packed into the storage partition
 * by the build) and give its id to FORM_S / ONE_S.
 * Type and weakness (pk_type_t) are those of watcher-dungeon's battle data.
 * Forms without a sprite show a coloured placeholder with the first character
 * of the name. Every name here is scanned by tools/gen_fonts.ps1, so re-run it
 * after adding or renaming characters.
 */

#define FORM_S(n, c, s, t, w) { .name = (n), .color = (c), .sprite_id = (s), .type = (t), .weakness = (w) }
#define ONE_S(n, c, s, t, w) { .forms = { FORM_S(n, c, s, t, w) }, .form_count = 1 }

const pk_character_t pk_characters[] = {
    { .forms = { FORM_S("妙蛙種子", 0x3FA34D, "bulbasaur", PK_TYPE_GRASS, PK_TYPE_FIRE), FORM_S("妙蛙草", 0x2E8B57, "ivysaur", PK_TYPE_GRASS, PK_TYPE_FIRE), FORM_S("妙蛙花", 0x1F6E43, "venusaur", PK_TYPE_GRASS, PK_TYPE_FIRE) }, .form_count = 3 },
    { .forms = { FORM_S("小火龍", 0xF08030, "charmander", PK_TYPE_FIRE, PK_TYPE_WATER), FORM_S("火恐龍", 0xD8582A, "charmeleon", PK_TYPE_FIRE, PK_TYPE_WATER), FORM_S("噴火龍", 0xC0392B, "charizard", PK_TYPE_FIRE, PK_TYPE_WATER) }, .form_count = 3 },
    { .forms = { FORM_S("傑尼龜", 0x6890F0, "squirtle", PK_TYPE_WATER, PK_TYPE_ELECTRIC), FORM_S("卡咪龜", 0x4A6FD0, "wartortle", PK_TYPE_WATER, PK_TYPE_ELECTRIC), FORM_S("水箭龜", 0x2F4FA8, "blastoise", PK_TYPE_WATER, PK_TYPE_ELECTRIC) }, .form_count = 3 },
    ONE_S("皮卡丘", 0xE5B800, "pikachu", PK_TYPE_ELECTRIC, PK_TYPE_FIGHTING),
    ONE_S("伊布", 0xA0703C, "eevee", PK_TYPE_COLORLESS, PK_TYPE_FIGHTING),
    ONE_S("夢幻", 0xE07AB0, "mew", PK_TYPE_PSYCHIC, PK_TYPE_DARK),
    ONE_S("急凍鳥", 0x5BC0DE, "articuno", PK_TYPE_WATER, PK_TYPE_STEEL),
    ONE_S("閃電鳥", 0xD4A017, "zapdos", PK_TYPE_ELECTRIC, PK_TYPE_FIGHTING),
    ONE_S("火焰鳥", 0xE8571E, "moltres", PK_TYPE_FIRE, PK_TYPE_WATER),
    ONE_S("臭泥", 0x8E5BB0, "grimer", PK_TYPE_DARK, PK_TYPE_FIGHTING),
    ONE_S("大岩蛇", 0x8D7B68, "onix", PK_TYPE_FIGHTING, PK_TYPE_GRASS),
    ONE_S("凱羅斯", 0x7A5230, "pinsir", PK_TYPE_GRASS, PK_TYPE_FLYING),
    ONE_S("耿鬼", 0x5B3F8C, "gengar", PK_TYPE_DARK, PK_TYPE_PSYCHIC),
    ONE_S("巨金怪", 0x4F7CAC, "metagross", PK_TYPE_STEEL, PK_TYPE_FIRE),
    ONE_S("路卡利歐", 0x3A6EA5, "lucario", PK_TYPE_FIGHTING, PK_TYPE_FIRE),
    ONE_S("七夕青鳥", 0x7FB3E0, "altaria", PK_TYPE_FLYING, PK_TYPE_WATER),
    ONE_S("快龍", 0xE39A3B, "dragonite", PK_TYPE_DRAGON, PK_TYPE_DRAGON),
    ONE_S("甲賀忍蛙", 0x2C4F8C, "greninja", PK_TYPE_WATER, PK_TYPE_GRASS),
    ONE_S("小鍛匠", 0xD9779A, "tinkatink", PK_TYPE_PSYCHIC, PK_TYPE_FIRE),
    ONE_S("勾魂眼", 0x4B3B6B, "sableye", PK_TYPE_DARK, PK_TYPE_PSYCHIC),
    ONE_S("波士可多拉", 0x6E7B86, "aggron", PK_TYPE_STEEL, PK_TYPE_FIGHTING),
    ONE_S("列空坐", 0x2F8F5B, "rayquaza", PK_TYPE_DRAGON, PK_TYPE_DRAGON),
    ONE_S("吉利蛋", 0xF2A2B8, "chansey", PK_TYPE_COLORLESS, PK_TYPE_FIGHTING),
};

const size_t pk_character_count = sizeof(pk_characters) / sizeof(pk_characters[0]);

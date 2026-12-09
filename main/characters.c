#include "characters.h"

/*
 * Character list.
 *
 * Animated portraits: convert a sprite sheet with tools/gen_sprite.ps1
 * (it writes main/images/spr_<id>.c), declare it below and use FORM_S / ONE_S.
 * Forms without a sprite show a coloured placeholder with the first character
 * of the name. Every name here is scanned by tools/gen_fonts.ps1, so re-run it
 * after adding or renaming characters.
 */

extern const pk_sprite_t spr_bulbasaur, spr_ivysaur, spr_venusaur;
extern const pk_sprite_t spr_charmander, spr_charmeleon, spr_charizard;
extern const pk_sprite_t spr_squirtle, spr_wartortle, spr_blastoise;
extern const pk_sprite_t spr_pikachu, spr_eevee, spr_mew, spr_articuno, spr_zapdos, spr_moltres;
extern const pk_sprite_t spr_grimer, spr_onix, spr_pinsir, spr_gengar, spr_metagross, spr_lucario;
extern const pk_sprite_t spr_altaria, spr_dragonite, spr_greninja, spr_tinkatink, spr_sableye;
extern const pk_sprite_t spr_aggron, spr_rayquaza, spr_chansey;

#define FORM_S(n, c, s) { .name = (n), .color = (c), .sprite = (s) }
#define FORM(n, c) FORM_S(n, c, NULL)
#define ONE_S(n, c, s) { .forms = { FORM_S(n, c, s) }, .form_count = 1 }
#define ONE(n, c) ONE_S(n, c, NULL)

const pk_character_t pk_characters[] = {
    { .forms = { FORM_S("妙蛙種子", 0x3FA34D, &spr_bulbasaur), FORM_S("妙蛙草", 0x2E8B57, &spr_ivysaur), FORM_S("妙蛙花", 0x1F6E43, &spr_venusaur) }, .form_count = 3 },
    { .forms = { FORM_S("小火龍", 0xF08030, &spr_charmander), FORM_S("火恐龍", 0xD8582A, &spr_charmeleon), FORM_S("噴火龍", 0xC0392B, &spr_charizard) }, .form_count = 3 },
    { .forms = { FORM_S("傑尼龜", 0x6890F0, &spr_squirtle), FORM_S("卡咪龜", 0x4A6FD0, &spr_wartortle), FORM_S("水箭龜", 0x2F4FA8, &spr_blastoise) }, .form_count = 3 },
    ONE_S("皮卡丘", 0xE5B800, &spr_pikachu),
    ONE_S("伊布", 0xA0703C, &spr_eevee),
    ONE_S("夢幻", 0xE07AB0, &spr_mew),
    ONE_S("急凍鳥", 0x5BC0DE, &spr_articuno),
    ONE_S("閃電鳥", 0xD4A017, &spr_zapdos),
    ONE_S("火焰鳥", 0xE8571E, &spr_moltres),
    ONE_S("臭泥", 0x8E5BB0, &spr_grimer),
    ONE_S("大岩蛇", 0x8D7B68, &spr_onix),
    ONE_S("凱羅斯", 0x7A5230, &spr_pinsir),
    ONE_S("耿鬼", 0x5B3F8C, &spr_gengar),
    ONE_S("巨金怪", 0x4F7CAC, &spr_metagross),
    ONE_S("路卡利歐", 0x3A6EA5, &spr_lucario),
    ONE_S("七夕青鳥", 0x7FB3E0, &spr_altaria),
    ONE_S("快龍", 0xE39A3B, &spr_dragonite),
    ONE_S("甲賀忍蛙", 0x2C4F8C, &spr_greninja),
    ONE_S("小鍛匠", 0xD9779A, &spr_tinkatink),
    ONE_S("勾魂眼", 0x4B3B6B, &spr_sableye),
    ONE_S("波士可多拉", 0x6E7B86, &spr_aggron),
    ONE_S("列空坐", 0x2F8F5B, &spr_rayquaza),
    ONE_S("吉利蛋", 0xF2A2B8, &spr_chansey),
};

const size_t pk_character_count = sizeof(pk_characters) / sizeof(pk_characters[0]);

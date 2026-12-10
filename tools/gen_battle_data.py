"""Generates the PLAKORO battle data (main/battle_data.h, main/battle_data.c)
from the VG project's data/plakoro_*.json.

    python tools/gen_battle_data.py <path-to-VG>

Reads
    data/plakoro_character_stats.json   type, weakness, max HP, height
    data/plakoro_moves.json             196 standard + 8 promo moves per character die
    data/plakoro_move_effects.json      parsed effect actions for those moves
    data/plakoro_evolution_sets.json    3 evolution lines, per-stage HP, dice, moves
    data/plakoro_rules_qa.json          rule constants
and the portrait ids in assets/sprites/ids.json of this project.

Every action / condition type and every action field must be known to this
script: anything new in VG makes the conversion fail, so the firmware never
silently drops an effect. Add the new type to ACTION_KINDS / CONDITION_KINDS
(and handle it in the firmware) when that happens.

All text stays as UTF-8 in battle_data.c, so tools/gen_fonts.ps1 picks up the
move names and effect texts. Re-run gen_fonts.ps1 after this script.
"""
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# pk_type_t order; also the order of bimg_types[] (tools/gen_battle_images.ps1).
TYPES = [
    ("GRASS", "草"), ("FIRE", "火"), ("WATER", "水"), ("ELECTRIC", "雷"),
    ("PSYCHIC", "超"), ("FIGHTING", "格"), ("DARK", "惡"), ("STEEL", "鋼"),
    ("DRAGON", "龍"), ("FLYING", "飛"), ("COLORLESS", "無"),
]
TYPE_ALIASES = {"鬥": "格"}           # VG shows 格 as 鬥; the data uses both
MOVE_TYPE_EVOLUTION = "進化"          # type of the 進化機會! moves

# pk_face_t order; also the order of bimg_faces[] (VG PlakoroCharacterDieCatalog).
FACES = [
    ("STANDING", "站立"), ("UPSIDE_DOWN", "倒立"), ("SUPINE", "仰躺"),
    ("PRONE", "趴臥"), ("LYING_LEFT", "橫躺左"), ("LYING_RIGHT", "橫躺右"),
]

# Every action type in plakoro_move_effects.json / evolution battle_rules.
ACTION_KINDS = [
    "bonus_damage", "set_damage", "double_move_damage", "damage_self",
    "damage_per_successful_character_roll", "damage_per_energy_type",
    "damage_per_most_common_energy", "copy_last_opponent_move_printed_damage",
    "opponent_character_die_check", "opponent_character_die_checks",
    "ignore_weakness", "prevent_self_damage_from_move", "move_fails",
    "heal", "heal_to_max", "heal_per_energy_type",
    "character_roll_count", "repeat_character_die_until_failure",
    "repeat_named_move_until_failure",
    "next_turn_energy_dice_modifier", "next_turn_opponent_energy_rerolls",
    "next_turn_character_rerolls", "set_next_turn_character_rerolls",
    "next_turn_no_character_die", "next_turn_forced_character_face",
    "next_turn_copy_character_face",
    "next_turn_damage_reduction", "additional_next_turn_damage_reduction",
    "next_turn_damage_reduction_per_energy_type",
    "next_turn_damage_threshold_immunity", "next_turn_move_damage_immunity",
    "next_turn_conditional_move_damage_immunity", "next_turn_conditional_move_fail",
    "next_turn_forbid_chosen_opponent_move", "next_turn_choose_opponent_move",
    "reconfigure_one_energy_die", "evolution_attempt", "extra_turn",
]
CONDITION_KINDS = [
    "self_hp_at_most", "opponent_pokemon_type",
    "self_previous_move_energy_failed", "opponent_previous_move_energy_failed",
    "self_previous_move_named_and_energy_succeeded",
    "opponent_previous_turn_dealt_no_move_damage",
]
SIDES = {"self": "PK_SIDE_SELF", "opponent": "PK_SIDE_OPPONENT"}
AMOUNT_KEYS = ("amount", "amount_per_icon", "amount_per_success")
COUNT_KEYS = ("count", "dice_count")
SOURCE_KINDS = {"standard": "PK_MOVE_STANDARD", "promo": "PK_MOVE_PROMO", "evolution": "PK_MOVE_EVOLUTION"}
MAX_COST = 8


class DataError(Exception):
    pass


def load(path):
    with open(path, encoding="utf-8-sig") as f:   # ids.json has a BOM
        return json.load(f)


def type_enum(name, what):
    name = TYPE_ALIASES.get(name, name)
    for i, (sym, zh) in enumerate(TYPES):
        if zh == name:
            return "PK_TYPE_" + sym
    raise DataError(f"unknown type '{name}' in {what}")


def face_index(name, what):
    n = name.replace("（", "").replace("）", "").replace("(", "").replace(")", "")
    for i, (_, zh) in enumerate(FACES):
        if zh == n:
            return i
    raise DataError(f"unknown character die face '{name}' in {what}")


def face_mask(names, what):
    m = 0
    for n in names:
        m |= 1 << face_index(n, what)
    return m


def c_str(s):
    if s is None:
        return "NULL"
    s = s.replace("\\", "\\\\").replace("\"", "\\\"").replace("\n", "\\n").replace("\r", "")
    return f"\"{s}\""


def parse_damage(v, what):
    if v in ("", None):
        return -1
    try:
        return int(v)
    except ValueError:
        raise DataError(f"printed damage '{v}' is not a number in {what}")


class Emitter:
    """Collects the static arrays the move table points into."""

    def __init__(self):
        self.conds = []      # C initializer strings
        self.actions = []
        self.rows = []

    def condition(self, c, what):
        kind = c.get("type")
        if kind not in CONDITION_KINDS:
            raise DataError(f"unknown condition type '{kind}' in {what}")
        known = {"type", "value", "move_name"}
        extra = set(c) - known
        if extra:
            raise DataError(f"unknown condition field(s) {sorted(extra)} in {what}")
        value, ptype, move = 0, "PK_TYPE_NONE", None
        if kind == "self_hp_at_most":
            value = int(c["value"])
        elif kind == "opponent_pokemon_type":
            ptype = type_enum(c["value"], what)
        elif "value" in c:
            raise DataError(f"unexpected value in condition {kind} in {what}")
        if "move_name" in c:
            move = c["move_name"]
        return (f"{{ .kind = PK_COND_{kind.upper()}, .value = {value}, .type = {ptype}, "
                f".move_name = {c_str(move)} }}")

    def action(self, a, what):
        kind = a.get("type")
        if kind not in ACTION_KINDS:
            raise DataError(f"unknown action type '{kind}' in {what}")
        known = {"type", "target", "beneficiary", "attacker", "chooser", "energy_type", "face", "faces",
                 "move_name", "owned_chips_only", "conditions"} | set(AMOUNT_KEYS) | set(COUNT_KEYS)
        extra = set(a) - known
        if extra:
            raise DataError(f"unknown action field(s) {sorted(extra)} in {kind} in {what}")
        amounts = [k for k in AMOUNT_KEYS if k in a]
        counts = [k for k in COUNT_KEYS if k in a]
        if len(amounts) > 1 or len(counts) > 1:
            raise DataError(f"{kind} has several amounts/counts {amounts + counts} in {what}")

        def side(key):
            v = a.get(key)
            if v is None:
                return "PK_SIDE_NONE"
            if v not in SIDES:
                raise DataError(f"unknown {key} '{v}' in {kind} in {what}")
            return SIDES[v]

        fm = 0
        if "face" in a:
            fm |= face_mask([a["face"]], what)
        if "faces" in a:
            fm |= face_mask(a["faces"], what)
        conds = a.get("conditions", [])
        first = len(self.conds)
        for c in conds:
            self.conds.append(self.condition(c, what))
        cond_ref = f"&battle_conds[{first}]" if conds else "NULL"
        return (f"{{ .kind = PK_ACT_{kind.upper()}, .target = {side('target')}, "
                f".beneficiary = {side('beneficiary')}, .attacker = {side('attacker')}, .chooser = {side('chooser')}, "
                f".amount = {int(a[amounts[0]]) if amounts else 0}, .count = {int(a[counts[0]]) if counts else 0}, "
                f".energy_type = {type_enum(a['energy_type'], what) if 'energy_type' in a else 'PK_TYPE_NONE'}, "
                f".face_mask = 0x{fm:02x}, .owned_chips_only = {'true' if a.get('owned_chips_only') else 'false'}, "
                f".move_name = {c_str(a.get('move_name'))}, .conds = {cond_ref}, .cond_count = {len(conds)} }}")

    def action_list(self, actions, what):
        if not actions:
            return "NULL", 0
        first = len(self.actions)
        for a in actions:
            self.actions.append(None)          # reserve contiguous slots
        for i, a in enumerate(actions):
            self.actions[first + i] = self.action(a, what)
        return f"&battle_actions[{first}]", len(actions)

    def row_list(self, rows, what):
        if not rows:
            return "NULL", 0
        built = []
        for r in rows:
            extra = set(r) - {"directions", "actions", "source_text"}
            if extra:
                raise DataError(f"unknown row field(s) {sorted(extra)} in {what}")
            acts, n = self.action_list(r["actions"], what)
            built.append(f"{{ .face_mask = 0x{face_mask(r['directions'], what):02x}, .actions = {acts}, "
                         f".action_count = {n}, .text = {c_str(r.get('source_text', ''))} }}")
        first = len(self.rows)
        self.rows.extend(built)
        return f"&battle_rows[{first}]", len(rows)


def build(vg):
    data = os.path.join(vg, "data")
    stats = load(os.path.join(data, "plakoro_character_stats.json"))
    moves_json = load(os.path.join(data, "plakoro_moves.json"))
    effects = load(os.path.join(data, "plakoro_move_effects.json"))["moves"]
    evo = load(os.path.join(data, "plakoro_evolution_sets.json"))
    rules = load(os.path.join(data, "plakoro_rules_qa.json"))
    sprite_ids = load(os.path.join(ROOT, "assets", "sprites", "ids.json"))
    sprite_bin = os.path.join(ROOT, "assets", "sprites", "bin")

    # --- name -> portrait id (ids.json uses some different spellings)
    aliases = dict(stats.get("name_aliases", {}))            # 烈空座 / 列空座 -> 烈空坐
    aliases.setdefault("列空坐", "烈空坐")                     # spelling used by the HP tool and ids.json
    portrait = {}
    for name, sid in sprite_ids.items():
        portrait[aliases.get(name, name)] = sid
    portrait.setdefault("波士可多拉", "aggron")                 # sheet converted separately (aggron.webp)

    # --- moves, in a fixed order: per character die, then evolution sets
    em = Emitter()
    moves = []            # dicts with the C initializer and metadata
    move_index = {}

    def add_move(m, rules_entry, what):
        if m["id"] in move_index:
            raise DataError(f"duplicate move id {m['id']}")
        cost = m.get("energy_cost", [])
        if len(cost) > MAX_COST:
            raise DataError(f"{what}: energy cost has {len(cost)} icons, more than {MAX_COST}")
        cost_c = ", ".join(type_enum(t, what) for t in cost) or "0"
        if m["type"] == MOVE_TYPE_EVOLUTION:
            mtype = "PK_TYPE_EVOLUTION"
        else:
            mtype = type_enum(m["type"], what)
        known_entry = {"pokemon", "move_name", "base_actions", "character_roll_count", "orientation_rows", "unparsed_text"}
        extra = set(rules_entry) - known_entry
        if extra:
            raise DataError(f"unknown effect field(s) {sorted(extra)} in {what}")
        if rules_entry.get("unparsed_text"):
            raise DataError(f"{what} has unparsed effect text {rules_entry['unparsed_text']}")
        base, nbase = em.action_list(rules_entry.get("base_actions", []), what)
        rows, nrows = em.row_list(rules_entry.get("orientation_rows", []), what)
        kind = SOURCE_KINDS.get(m.get("source_kind"))
        if kind is None:
            raise DataError(f"unknown source_kind '{m.get('source_kind')}' in {what}")
        init = (f"    {{ .id = {c_str(m['id'])}, .name = {c_str(m['name_zh'])}, .pokemon = {c_str(m['pokemon'])},\n"
                f"      .type = {mtype}, .kind = {kind}, .cost = {{ {cost_c} }}, .cost_count = {len(cost)},\n"
                f"      .printed_damage = {parse_damage(m.get('printed_damage'), what)}, "
                f".success_faces = 0x{face_mask(m.get('success_directions', []), what):02x}, "
                f".character_rolls = {int(rules_entry.get('character_roll_count', 1))},\n"
                f"      .effect = {c_str(m.get('effect', ''))},\n"
                f"      .dice_effect = {c_str(m.get('dice_effect', ''))},\n"
                f"      .base_actions = {base}, .base_action_count = {nbase}, .rows = {rows}, .row_count = {nrows} }},")
        move_index[m["id"]] = len(moves)
        moves.append({"init": init, "m": m})

    char_moves = {}
    for c in moves_json["characters"]:
        ids = []
        for m in c["moves"]:
            what = f"move {m['id']} ({m['name_zh']})"
            if m["id"] not in effects:
                raise DataError(f"{what} has no entry in plakoro_move_effects.json")
            add_move(m, effects[m["id"]], what)
            ids.append(m["id"])
        char_moves[aliases.get(c["pokemon"], c["pokemon"])] = ids
    for s in evo["sets"]:
        for g in s["stages"]:
            ids = []
            for m in g["moves"]:
                what = f"evolution move {m['id']} ({m['name_zh']})"
                if "battle_rules" not in m:
                    raise DataError(f"{what} has no battle_rules")
                add_move(m, m["battle_rules"], what)
                ids.append(m["id"])
            name = aliases.get(g["pokemon"], g["pokemon"])
            char_moves.setdefault(name, []).extend(i for i in ids if i not in char_moves.get(name, []))
    unused_effects = set(effects) - set(move_index)
    if unused_effects:
        raise DataError(f"effects without a move: {sorted(unused_effects)}")

    # --- characters (all 29 in plakoro_character_stats.json)
    chars = []
    char_index = {}
    for name, st in stats["characters"].items():
        what = f"character {name}"
        sid = portrait.get(name)
        if sid is None:
            raise DataError(f"{what} has no portrait id in assets/sprites/ids.json")
        if not os.path.exists(os.path.join(sprite_bin, sid + ".spr")):
            raise DataError(f"{what}: portrait assets/sprites/bin/{sid}.spr is missing")
        mids = char_moves.get(name, [])
        if not mids:
            raise DataError(f"{what} has no moves")
        char_index[name] = len(chars)
        chars.append({"name": name, "st": st, "sid": sid, "moves": [move_index[i] for i in mids], "what": what})
    for n in char_moves:
        if n not in char_index:
            raise DataError(f"moves for unknown character '{n}'")

    # --- evolution sets
    evo_sets = []
    for s in evo["sets"]:
        stages = []
        for g in s["stages"]:
            name = aliases.get(g["pokemon"], g["pokemon"])
            if name not in char_index:
                raise DataError(f"evolution set {s['id']}: unknown stage {name}")
            stages.append({"char": char_index[name], "hp": int(g["hp"]), "dice": int(g["energy_dice"]),
                           "moves": [move_index[m["id"]] for m in g["moves"]]})
        evo_sets.append({"s": s, "stages": stages})

    # --- rule constants
    core = rules["core_rules"]
    evr = rules["evolution_rules"]
    hp_steps = {b["hp"] - a["hp"] for e in evo_sets for a, b in zip(e["stages"], e["stages"][1:])}
    if len(hp_steps) != 1:
        raise DataError(f"evolution HP steps differ between stages: {sorted(hp_steps)}")
    if core["simultaneous_hp_zero_result"] != "active_move_player_loses":
        raise DataError(f"unknown simultaneous_hp_zero_result '{core['simultaneous_hp_zero_result']}'")
    consts = {
        "PK_START_HP": core["starting_hp"],
        "PK_ENERGY_DICE_PER_TURN": core["normal_energy_dice"],
        "PK_FIRST_TURN_ENERGY_DICE": core["first_player_first_turn_energy_dice"],
        "PK_MOVES_PER_DECK": core["move_cards_required"],
        "PK_WEAKNESS_BONUS": core["weakness_bonus"]["damage"],
        "PK_SIMULTANEOUS_ZERO_ACTIVE_LOSES": 1,
        "PK_EVO_DIE_SUCCESS_FACES": evr["dice"]["success_face_count"],
        "PK_EVO_DIE_FAILURE_FACES": evr["dice"]["failure_face_count"],
        "PK_EVO_HP_BONUS": hp_steps.pop(),
        "PK_EVO_ENERGY_DICE": evr["deck_building"]["energy_dice_total"],
    }

    # --- default energy die (VG plakoro_menu_screen.gd _default_energy_die)
    default_die = {"male": "水", "female": "格", "single": ["草", "火"], "dual": [["草", "草"], ["火", "火"]]}

    return {"consts": consts, "em": em, "moves": moves, "chars": chars, "evo": evo_sets,
            "die": default_die, "aliases": aliases, "counts": (len(moves_json["characters"]), len(moves))}


def write_header(path, d):
    L = []
    L.append("/* Generated by tools/gen_battle_data.py from the VG project - do not edit. */")
    L.append("#pragma once")
    L.append("")
    L.append("#include <stdbool.h>")
    L.append("#include <stddef.h>")
    L.append("#include <stdint.h>")
    L.append("")
    L.append("/* ---- Rule constants (data/plakoro_rules_qa.json) ---- */")
    for k, v in d["consts"].items():
        L.append(f"#define {k:36s} {v}")
    L.append(f"#define {'PK_MAX_MOVE_COST':36s} {MAX_COST}")
    L.append("")
    L.append("/* Pokemon / energy type. Order = bimg_types[] in battle_images.c. */")
    L.append("typedef enum {")
    for sym, zh in TYPES:
        L.append(f"    PK_TYPE_{sym},{' ' * (12 - len(sym))}/* {zh} */")
    L.append("    PK_TYPE_COUNT,")
    L.append("    PK_TYPE_EVOLUTION = PK_TYPE_COUNT, /* move type of 進化機會! (no type icon) */")
    L.append("    PK_TYPE_NONE = 0xFF,")
    L.append("} pk_type_t;")
    L.append("")
    L.append("/* Character die face. Order = bimg_faces[]; face masks use bit (1 << face). */")
    L.append("typedef enum {")
    for sym, zh in FACES:
        L.append(f"    PK_FACE_{sym},{' ' * (12 - len(sym))}/* {zh} */")
    L.append("    PK_FACE_COUNT,")
    L.append("} pk_face_t;")
    L.append("#define PK_FACE_BIT(f) ((uint8_t)(1u << (f)))")
    L.append("")
    L.append("typedef enum { PK_SIDE_NONE, PK_SIDE_SELF, PK_SIDE_OPPONENT } pk_side_t;")
    L.append("")
    L.append("typedef enum {")
    for k in CONDITION_KINDS:
        L.append(f"    PK_COND_{k.upper()},")
    L.append("    PK_COND_KIND_COUNT,")
    L.append("} pk_cond_kind_t;")
    L.append("")
    L.append("typedef enum {")
    for k in ACTION_KINDS:
        L.append(f"    PK_ACT_{k.upper()},")
    L.append("    PK_ACT_KIND_COUNT,")
    L.append("} pk_action_kind_t;")
    L.append("")
    L.append("""/* Condition that must hold for an action to apply. */
typedef struct {
    uint8_t kind;               /* pk_cond_kind_t */
    int16_t value;              /* SELF_HP_AT_MOST: HP */
    uint8_t type;               /* OPPONENT_POKEMON_TYPE: pk_type_t */
    const char *move_name;      /* SELF_PREVIOUS_MOVE_NAMED_AND_ENERGY_SUCCEEDED */
} pk_condition_t;

/* One parsed effect (data/plakoro_move_effects.json). */
typedef struct {
    uint8_t kind;               /* pk_action_kind_t */
    uint8_t target;             /* pk_side_t */
    uint8_t beneficiary;        /* pk_side_t, damage reduction / immunity */
    uint8_t attacker;           /* pk_side_t, damage reduction / immunity */
    uint8_t chooser;            /* pk_side_t, who picks the move / dice */
    int16_t amount;             /* amount, amount_per_icon or amount_per_success */
    uint8_t count;              /* count or dice_count */
    uint8_t energy_type;        /* pk_type_t or PK_TYPE_NONE */
    uint8_t face_mask;          /* face / faces, PK_FACE_BIT */
    bool owned_chips_only;
    const char *move_name;      /* repeat_named_move_until_failure */
    const pk_condition_t *conds;
    uint8_t cond_count;
} pk_action_t;

/* Effects applied when the character die lands on one of face_mask. */
typedef struct {
    uint8_t face_mask;
    const pk_action_t *actions;
    uint8_t action_count;
    const char *text;           /* effect text as parsed */
} pk_effect_row_t;

typedef enum { PK_MOVE_STANDARD, PK_MOVE_PROMO, PK_MOVE_EVOLUTION } pk_move_kind_t;

typedef struct {
    const char *id;
    const char *name;
    const char *pokemon;        /* character the card belongs to */
    uint8_t type;               /* pk_type_t, PK_TYPE_EVOLUTION for 進化機會! */
    uint8_t kind;               /* pk_move_kind_t */
    uint8_t cost[PK_MAX_MOVE_COST]; /* energy icons needed, pk_type_t; COLORLESS = any */
    uint8_t cost_count;
    int16_t printed_damage;     /* -1: no printed damage */
    uint8_t success_faces;      /* character die faces that count as success */
    uint8_t character_rolls;    /* character die rolls */
    const char *effect;         /* card text */
    const char *dice_effect;    /* character die effect text */
    const pk_action_t *base_actions; /* applied whenever the energy check succeeds */
    uint8_t base_action_count;
    const pk_effect_row_t *rows;
    uint8_t row_count;
} pk_move_t;

typedef struct {
    const char *name;
    uint8_t type;               /* pk_type_t */
    uint8_t weakness;           /* pk_type_t */
    int16_t max_hp;
    uint16_t height_cm;
    const char *sprite_id;      /* portrait id in the storage sprite pack */
    const uint16_t *moves;      /* indices into pk_moves */
    uint8_t move_count;
} pk_battle_character_t;

typedef struct {
    uint16_t character;         /* index into pk_battle_characters */
    int16_t hp;
    uint8_t energy_dice;
    const uint16_t *moves;      /* this stage's move pool, indices into pk_moves */
    uint8_t move_count;
} pk_evo_stage_t;

/* Evolution line. Stage 0 may also use the character's starter moves. */
typedef struct {
    const char *id;
    const char *name;
    uint8_t type;
    uint8_t weakness;
    pk_evo_stage_t stages[3];
    uint8_t stage_count;
} pk_evo_set_t;

/* Energy die: fixed male / female faces, 2 single-chip faces, 2 dual-chip faces. */
typedef struct {
    uint8_t male;
    uint8_t female;
    uint8_t single[2];
    uint8_t dual[2][2];
} pk_energy_die_t;

typedef struct { const char *alias; const char *name; } pk_name_alias_t;

extern const pk_move_t pk_moves[];
extern const size_t pk_move_count;
extern const pk_battle_character_t pk_battle_characters[];
extern const size_t pk_battle_character_count;
extern const pk_evo_set_t pk_evo_sets[];
extern const size_t pk_evo_set_count;
extern const pk_energy_die_t pk_default_energy_die;
extern const pk_name_alias_t pk_name_aliases[];
extern const size_t pk_name_alias_count;""")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(L) + "\n")


def write_source(path, d):
    em = d["em"]
    L = ["/* Generated by tools/gen_battle_data.py from the VG project - do not edit. */",
         "#include \"battle_data.h\"", ""]
    L.append(f"static const pk_condition_t battle_conds[{max(1, len(em.conds))}] = {{")
    L += [f"    {c}," for c in em.conds] or ["    { 0 },"]
    L.append("};")
    L.append("")
    L.append(f"static const pk_action_t battle_actions[{len(em.actions)}] = {{")
    L += [f"    {a}," for a in em.actions]
    L.append("};")
    L.append("")
    L.append(f"static const pk_effect_row_t battle_rows[{len(em.rows)}] = {{")
    L += [f"    {r}," for r in em.rows]
    L.append("};")
    L.append("")
    L.append("const pk_move_t pk_moves[] = {")
    for i, m in enumerate(d["moves"]):
        L.append(f"    /* {i} */")
        L.append(m["init"])
    L.append("};")
    L.append("const size_t pk_move_count = sizeof(pk_moves) / sizeof(pk_moves[0]);")
    L.append("")
    for i, c in enumerate(d["chars"]):
        L.append(f"static const uint16_t char_moves_{i}[] = {{ {', '.join(map(str, c['moves']))} }};")
    L.append("")
    L.append("const pk_battle_character_t pk_battle_characters[] = {")
    for i, c in enumerate(d["chars"]):
        st = c["st"]
        L.append(f"    {{ .name = {c_str(c['name'])}, .type = {type_enum(st['pokemon_type'], c['what'])}, "
                 f".weakness = {type_enum(st['weakness'], c['what'])}, .max_hp = {int(st['max_hp'])}, "
                 f".height_cm = {round(float(st['height_m']) * 100)}, .sprite_id = {c_str(c['sid'])}, "
                 f".moves = char_moves_{i}, .move_count = {len(c['moves'])} }},")
    L.append("};")
    L.append("const size_t pk_battle_character_count = sizeof(pk_battle_characters) / sizeof(pk_battle_characters[0]);")
    L.append("")
    for si, e in enumerate(d["evo"]):
        for gi, g in enumerate(e["stages"]):
            L.append(f"static const uint16_t evo_moves_{si}_{gi}[] = {{ {', '.join(map(str, g['moves']))} }};")
    L.append("")
    L.append("const pk_evo_set_t pk_evo_sets[] = {")
    for si, e in enumerate(d["evo"]):
        s = e["s"]
        what = f"evolution set {s['id']}"
        L.append(f"    {{ .id = {c_str(s['id'])}, .name = {c_str(s['name'])}, .type = {type_enum(s['type'], what)}, "
                 f".weakness = {type_enum(s['weakness'], what)}, .stage_count = {len(e['stages'])}, .stages = {{")
        for gi, g in enumerate(e["stages"]):
            L.append(f"        {{ .character = {g['char']}, .hp = {g['hp']}, .energy_dice = {g['dice']}, "
                     f".moves = evo_moves_{si}_{gi}, .move_count = {len(g['moves'])} }},")
        L.append("    } },")
    L.append("};")
    L.append("const size_t pk_evo_set_count = sizeof(pk_evo_sets) / sizeof(pk_evo_sets[0]);")
    L.append("")
    die = d["die"]
    t = lambda x: type_enum(x, "default energy die")
    L.append("/* VG die editor default: male 水, female 格, single 草 / 火, dual 草草 / 火火 */")
    L.append(f"const pk_energy_die_t pk_default_energy_die = {{ .male = {t(die['male'])}, .female = {t(die['female'])}, "
             f".single = {{ {t(die['single'][0])}, {t(die['single'][1])} }}, "
             f".dual = {{ {{ {t(die['dual'][0][0])}, {t(die['dual'][0][1])} }}, {{ {t(die['dual'][1][0])}, {t(die['dual'][1][1])} }} }} }};")
    L.append("")
    aliases = d["aliases"]
    L.append("const pk_name_alias_t pk_name_aliases[] = {")
    for a, n in aliases.items():
        L.append(f"    {{ {c_str(a)}, {c_str(n)} }},")
    L.append("};")
    L.append("const size_t pk_name_alias_count = sizeof(pk_name_aliases) / sizeof(pk_name_aliases[0]);")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(L) + "\n")


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    vg = os.path.abspath(sys.argv[1])
    try:
        d = build(vg)
    except (DataError, KeyError) as e:
        print(f"gen_battle_data: ERROR: {e}", file=sys.stderr)
        return 1
    main_dir = os.path.join(ROOT, "main")
    write_header(os.path.join(main_dir, "battle_data.h"), d)
    write_source(os.path.join(main_dir, "battle_data.c"), d)
    kinds = {}
    for m in d["moves"]:
        kinds[m["m"]["source_kind"]] = kinds.get(m["m"]["source_kind"], 0) + 1
    print(f"gen_battle_data: {len(d['chars'])} characters, {len(d['moves'])} moves {kinds}, "
          f"{len(d['evo'])} evolution sets, {len(d['em'].actions)} actions, {len(d['em'].rows)} effect rows, "
          f"{len(d['em'].conds)} conditions")
    return 0


if __name__ == "__main__":
    sys.exit(main())

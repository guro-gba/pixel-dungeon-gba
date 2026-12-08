// Emberdeep - game data tables.

#include "emb.h"
#include "emb_gfx_ids.h"

namespace emb
{

const uint8_t terrain_flags[T_COUNT] = {
    /* VOID */        TF_SOLID | TF_OPAQUE,
    /* FLOOR */       TF_PASS,
    /* WALL */        TF_SOLID | TF_OPAQUE,
    /* DOOR */        TF_PASS | TF_OPAQUE | TF_FLAMMABLE,
    /* DOOR_OPEN */   TF_PASS | TF_FLAMMABLE,
    /* SECRET_DOOR */ TF_SOLID | TF_OPAQUE | TF_SECRET,
    /* STAIRS_DOWN */ TF_PASS,
    /* STAIRS_UP */   TF_PASS,
    /* LIQUID */      TF_PASS | TF_LIQUID,
    /* GRASS */       TF_PASS | TF_FLAMMABLE,
    /* TALL_GRASS */  TF_PASS | TF_OPAQUE | TF_FLAMMABLE,
    /* TRAP_HIDDEN */ TF_PASS | TF_SECRET,
    /* TRAP */        TF_PASS | TF_AVOID,
    /* TRAP_USED */   TF_PASS,
    /* STATUE */      TF_SOLID,
    /* EMBERS */      TF_PASS,
    /* PEDESTAL */    TF_PASS,
    /* BOOKSHELF */   TF_SOLID | TF_OPAQUE | TF_FLAMMABLE,
    /* LOCKED_DOOR */ TF_SOLID | TF_OPAQUE,
};

const WeaponInfo weapon_info[WP_COUNT] = {
    { "Dagger",     2,  5, 10,  2 },
    { "Staff",      2,  6, 10,  0 },
    { "Short sword", 3, 8, 12,  1 },
    { "Mace",       4, 10, 13,  0 },
    { "Spear",      4, 13, 14,  1 },
    { "Axe",        5, 15, 15, -1 },
    { "Greatsword", 8, 22, 17, -2 },
};

const ArmorInfo armor_info[AR_COUNT] = {
    { "Robe",        1,  9,  1 },
    { "Leather vest", 3, 11, 0 },
    { "Chain shirt", 5, 13, -1 },
    { "Plate armor", 8, 16, -3 },
};

const char* const potion_names[PO_COUNT] = {
    "Healing", "Strength", "Fire", "Foul Gas", "Mindsight", "Swiftness", "Insight", "Shadows"
};

const char* const potion_colours[PO_COUNT] = {
    "crimson", "azure", "jade", "amber", "violet", "ivory", "onyx", "coral"
};

const char* const scroll_names[SC_COUNT] = {
    "Upgrade", "Identify", "Teleport", "Mapping", "Purity", "Fear", "Slumber", "Recharge"
};

const char* const scroll_runes[SC_COUNT] = {
    "ZOTH", "KAAL", "MIRU", "VESH", "ORNAK", "TEB", "ULGAR", "SHEN"
};

const char* const wand_names[WA_COUNT] = { "Sparks", "Frost", "Blinking", "Embers", "Venom" };
const char* const wand_woods[WA_COUNT] = { "birch", "ash", "yew", "elm", "rowan" };
const char* const ring_names[RI_COUNT] = { "Vitality", "Evasion", "Precision", "Stealth" };
const char* const ring_gems[RI_COUNT] = { "ruby", "topaz", "jade", "amethyst" };

const char* const class_names[HC_COUNT] = { "Knight", "Mage", "Rogue", "Ranger" };

const MonsterInfo monster_info[M_COUNT] = {
    // name           hp  acc eva dmin dmax dr  xp spd flags                                  rd   bolt
    { "cellar rat",    7,  8,  3,  1,  3,  0,  1, 10, 0,                              0, 0, 0,
      "A mangy rat, bold from hunger." },
    { "green slime",  12,  7,  1,  1,  4,  0,  2,  8, MF_SPLIT,                       0, 0, 0,
      "Cutting it only makes more of it." },
    { "kobold",       14, 10,  4,  2,  5,  1,  3, 10, 0,                              0, 0, 0,
      "A small, sly scavenger with a spear." },
    { "cave bat",     16, 13, 10,  2,  6,  0,  5, 20, MF_FLYING | MF_ERRATIC | MF_DRAIN, 0, 0, 0,
      "Flits about wildly and drinks blood." },
    { "goblin miner", 24, 14,  6,  3,  8,  2,  6, 10, MF_STEAL,                       0, 0, 0,
      "Greedy. Guard your purse." },
    { "cave spider",  22, 14,  8,  3,  7,  1,  6, 12, MF_POISON,                      0, 0, 0,
      "Its bite carries a slow venom." },
    { "skeleton",     36, 18,  6,  5, 11,  4,  9, 10, MF_UNDEAD,                      0, 0, 0,
      "Old bones, held together by spite." },
    { "wisp",         28, 18, 16,  4,  9,  0,  9, 12, MF_FLYING | MF_UNDEAD,          0, 0, 0,
      "A cold light that is hard to strike." },
    { "cultist",      32, 18,  8,  4,  9,  2, 10, 10, MF_RANGED,                      5, 10, gfx::FX_BOLT2,
      "Hurls bolts of shadow from afar." },
    { "fire imp",     38, 22, 14,  6, 12,  2, 12, 20, MF_FIRE | MF_BLINK,             0, 0, 0,
      "Quick, cruel and hard to pin down." },
    { "salamander",   50, 22,  8,  7, 14,  5, 13, 10, MF_FIRE,                        0, 0, 0,
      "Its bite sets flesh alight." },
    { "hellhound",    62, 25, 10,  9, 16,  4, 15, 15, MF_FIRE,                        0, 0, 0,
      "A burning hound that never tires." },
    { "Slime Monarch", 90, 14,  4,  3,  8,  2, 30,  8, MF_BOSS | MF_SUMMON,           0, 0, 0,
      "A bloated, crowned mass of ooze." },
    { "Iron Sentinel", 170, 20,  4,  8, 15,  8, 50,  7, MF_BOSS | MF_SLOW,             0, 0, 0,
      "An ancient guardian of the mines." },
    { "Bone Regent",  180, 24, 12,  6, 12,  4, 80, 10, MF_BOSS | MF_RANGED | MF_SUMMON | MF_BLINK | MF_UNDEAD,
      8, 14, gfx::FX_BOLT2,
      "A dead king who will not lie still." },
    { "Magma Wyrm",   300, 28, 10, 12, 22,  8, 120, 10, MF_BOSS | MF_RANGED | MF_FIRE,
      10, 18, gfx::FX_BOLT3,
      "Keeper of the Ember Heart." },
};

}

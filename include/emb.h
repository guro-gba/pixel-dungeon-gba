// Emberdeep - an original roguelike for the Game Boy Advance.
// Copyright (C) 2026. Released under the zlib license, see LICENSE.

#ifndef EMB_H
#define EMB_H

#include <stdint.h>
#include "bn_string.h"
#include "bn_string_view.h"

namespace emb
{

// ---------------------------------------------------------------------------
// Map
// ---------------------------------------------------------------------------

constexpr int W = 32;
constexpr int H = 32;
constexpr int N = W * H;
constexpr int MAX_DEPTH = 20;
constexpr int VIEW_RADIUS = 8;

inline int cx(int c) { return c % W; }
inline int cy(int c) { return c / W; }
inline int cell(int x, int y) { return y * W + x; }
inline bool inside(int x, int y) { return x >= 0 && y >= 0 && x < W && y < H; }

enum Terrain : uint8_t
{
    T_VOID, T_FLOOR, T_WALL, T_DOOR, T_DOOR_OPEN, T_SECRET_DOOR, T_STAIRS_DOWN, T_STAIRS_UP,
    T_LIQUID, T_GRASS, T_TALL_GRASS, T_TRAP_HIDDEN, T_TRAP, T_TRAP_USED, T_STATUE, T_EMBERS,
    T_PEDESTAL, T_BOOKSHELF, T_LOCKED_DOOR, T_COUNT
};

enum TerrainFlag : uint8_t
{
    TF_PASS = 1, TF_OPAQUE = 2, TF_FLAMMABLE = 4, TF_SECRET = 8, TF_SOLID = 16, TF_AVOID = 32, TF_LIQUID = 64
};

extern const uint8_t terrain_flags[T_COUNT];

enum TrapKind : uint8_t
{
    TRAP_NONE, TRAP_SPIKE, TRAP_FIRE, TRAP_TOXIC, TRAP_ALARM, TRAP_TELEPORT, TRAP_PARALYSIS, TRAP_COUNT
};

// ---------------------------------------------------------------------------
// Items
// ---------------------------------------------------------------------------

enum ItemKind : uint8_t
{
    IK_NONE, IK_WEAPON, IK_ARMOR, IK_POTION, IK_SCROLL, IK_WAND, IK_RING, IK_FOOD, IK_THROWN, IK_GOLD,
    IK_KEY, IK_HEART
};

enum WeaponType : uint8_t { WP_DAGGER, WP_STAFF, WP_SWORD, WP_MACE, WP_SPEAR, WP_AXE, WP_GREATSWORD, WP_COUNT };
enum ArmorType : uint8_t { AR_ROBE, AR_LEATHER, AR_CHAIN, AR_PLATE, AR_COUNT };
enum PotionType : uint8_t
{
    PO_HEALING, PO_STRENGTH, PO_FIRE, PO_TOXIC, PO_MINDSIGHT, PO_HASTE, PO_EXPERIENCE, PO_INVISIBILITY, PO_COUNT
};
enum ScrollType : uint8_t
{
    SC_UPGRADE, SC_IDENTIFY, SC_TELEPORT, SC_MAPPING, SC_PURITY, SC_FEAR, SC_SLUMBER, SC_RECHARGE, SC_COUNT
};
enum WandType : uint8_t { WA_SPARKS, WA_FROST, WA_BLINK, WA_FIRE, WA_VENOM, WA_COUNT };
enum RingType : uint8_t { RI_VITALITY, RI_EVASION, RI_ACCURACY, RI_SHADOWS, RI_COUNT };
enum FoodType : uint8_t { FO_RATION, FO_MEAT, FO_COUNT };
enum ThrownType : uint8_t { TH_DART, TH_KNIFE, TH_COUNT };

enum ItemFlag : uint8_t { IF_KNOWN = 1, IF_CURSED = 2 };

struct Item
{
    uint8_t kind = IK_NONE;
    uint8_t sub = 0;
    int8_t lvl = 0;
    uint8_t flags = 0;
    uint16_t qty = 0;
    uint8_t charges = 0;
    uint8_t max_charges = 0;

    [[nodiscard]] bool empty() const { return kind == IK_NONE; }
};

struct WeaponInfo { const char* name; uint8_t dmin, dmax, str; int8_t acc; };
struct ArmorInfo { const char* name; uint8_t dr, str; int8_t eva; };

extern const WeaponInfo weapon_info[WP_COUNT];
extern const ArmorInfo armor_info[AR_COUNT];
extern const char* const potion_names[PO_COUNT];
extern const char* const potion_colours[PO_COUNT];
extern const char* const scroll_names[SC_COUNT];
extern const char* const scroll_runes[SC_COUNT];
extern const char* const wand_names[WA_COUNT];
extern const char* const wand_woods[WA_COUNT];
extern const char* const ring_names[RI_COUNT];
extern const char* const ring_gems[RI_COUNT];

// ---------------------------------------------------------------------------
// Monsters
// ---------------------------------------------------------------------------

enum MonsterType : uint8_t
{
    M_RAT, M_SLIME, M_KOBOLD, M_BAT, M_GOBLIN, M_SPIDER, M_SKELETON, M_GHOST, M_CULTIST, M_IMP,
    M_SALAMANDER, M_HELLHOUND, M_SLIME_KING, M_GOLEM, M_LICH, M_WYRM, M_COUNT, M_NONE = 0xFF
};

enum MonsterFlag : uint16_t
{
    MF_FLYING = 1, MF_RANGED = 2, MF_POISON = 4, MF_SPLIT = 8, MF_STEAL = 16, MF_UNDEAD = 32, MF_FIRE = 64,
    MF_ERRATIC = 128, MF_DRAIN = 256, MF_SUMMON = 512, MF_BLINK = 1024, MF_BOSS = 2048, MF_SLOW = 4096
};

struct MonsterInfo
{
    const char* name;
    uint16_t hp;
    uint8_t acc, eva, dmin, dmax, dr, xp;
    uint8_t speed;      // actions per 10 hero turns
    uint16_t flags;
    uint8_t rdmin, rdmax; // ranged damage
    uint8_t bolt;        // fx bolt colour for ranged
    const char* desc;
};

extern const MonsterInfo monster_info[M_COUNT];

enum MonsterState : uint8_t { MS_SLEEP, MS_WANDER, MS_HUNT, MS_FLEE };

struct Monster
{
    uint8_t type = M_NONE;
    uint8_t state = MS_SLEEP;
    int16_t hp = 0;
    int16_t max_hp = 0;
    uint16_t pos = 0;
    uint16_t target = 0;
    int16_t energy = 0;
    uint8_t poison = 0;
    uint8_t burning = 0;
    uint8_t frozen = 0;
    uint8_t fear = 0;
    uint8_t cooldown = 0;
    uint8_t alerted = 0;  // visual "!" timer
    uint16_t loot = 0;    // stolen gold

    [[nodiscard]] bool alive() const { return type != M_NONE; }
    [[nodiscard]] const MonsterInfo& info() const { return monster_info[type]; }
};

// ---------------------------------------------------------------------------
// Levels
// ---------------------------------------------------------------------------

constexpr int MAX_MONS = 24;
constexpr int MAX_GROUND = 40;

struct GroundItem
{
    uint16_t pos = 0;
    Item item;
};

struct Level
{
    uint8_t terrain[N];
    uint8_t trap[N];
    uint8_t seen[N / 8];
    uint16_t entrance;
    uint16_t exit;
    uint8_t generated;
    uint8_t boss_alive;
    uint16_t spawn_timer;
    Monster mons[MAX_MONS];
    GroundItem items[MAX_GROUND];

    [[nodiscard]] bool is_seen(int c) const { return seen[c >> 3] & (1 << (c & 7)); }
    void set_seen(int c) { seen[c >> 3] |= uint8_t(1 << (c & 7)); }
};

// ---------------------------------------------------------------------------
// Hero
// ---------------------------------------------------------------------------

enum HeroClass : uint8_t { HC_KNIGHT, HC_MAGE, HC_ROGUE, HC_RANGER, HC_COUNT };
extern const char* const class_names[HC_COUNT];

constexpr int BAG_SIZE = 20;
constexpr int HUNGRY = 500;
constexpr int STARVING = 700;

struct Hero
{
    uint8_t cls;
    uint8_t str;
    uint8_t level;
    uint8_t quick;          // bag index of quick-slot item, 0xFF = none
    int16_t hp, max_hp;
    int16_t xp;
    int16_t hunger;
    uint16_t pos;
    uint16_t gold;
    Item weapon, armor, ring;
    Item bag[BAG_SIZE];
    uint8_t poison, burning, paralysed, haste, invisible, mindsight;
    uint8_t regen_acc;
    uint8_t equip_turns;
    uint8_t facing_left;
    uint8_t pad;
};

// ---------------------------------------------------------------------------
// Whole game state (everything here is saved)
// ---------------------------------------------------------------------------

struct Game
{
    uint32_t rng_state;
    uint32_t turns;
    uint32_t seed;
    Hero hero;
    uint8_t depth;
    uint8_t max_depth;
    uint8_t potion_look[PO_COUNT];   // type -> colour index
    uint8_t scroll_look[SC_COUNT];   // type -> rune index
    uint8_t wand_look[WA_COUNT];
    uint8_t ring_look[RI_COUNT];
    uint8_t potion_known;            // bitmask
    uint8_t scroll_known;
    uint8_t wand_known;
    uint8_t ring_known;
    uint16_t kills;
    uint8_t won;
    uint8_t dead;
    char death_cause[24];
};

extern Game g;
extern Level levels[MAX_DEPTH + 1];

// Transient state for the current level only.
struct World
{
    uint8_t visible[N];
    uint8_t fire[N];
    uint8_t gas_toxic[N];
    uint8_t gas_para[N];
    uint16_t dist_hero[N];
    uint16_t dist_tmp[N];
    uint16_t tick_acc;
};

extern World world;

inline Level& lvl() { return levels[g.depth]; }

// ---------------------------------------------------------------------------
// Random numbers (deterministic, saved with the game)
// ---------------------------------------------------------------------------

uint32_t rnd_u32();
int rnd(int n);                 // [0, n)
int rnd_range(int lo, int hi);  // [lo, hi]
bool chance(int percent);

// ---------------------------------------------------------------------------
// Level generation (level_gen.cpp)
// ---------------------------------------------------------------------------

void generate_level(int depth);
int zone_of(int depth);
bool is_boss_depth(int depth);
Item random_item(int depth);
Monster make_monster(int type, int pos, int depth);
int random_monster_type(int depth);

// ---------------------------------------------------------------------------
// Game logic (game.cpp)
// ---------------------------------------------------------------------------

enum TextColour : uint8_t { TC_WHITE, TC_RED, TC_GREEN, TC_YELLOW, TC_GREY, TC_CYAN, TC_ORANGE, TC_COUNT };

void msg(const bn::string_view& text, int colour = TC_WHITE);

void new_game(int cls, uint32_t seed);
void enter_level(int depth, bool descending);
void resume_level();  // after loading a save
void compute_fov();
void hero_moved_into(int pos);

bool hero_try_move(int dx, int dy, bool confirm_trap);
void hero_wait(bool search);
bool hero_interact();                       // A button
void hero_use_item(int bag_index);         // drink / read / eat / zap (non-targeted)
void hero_throw_item(int bag_index, int target);
void hero_zap_wand(int bag_index, int target);
void hero_drop_item(int bag_index);
void hero_equip(int bag_index);
void hero_unequip(int slot);                // 0 weapon, 1 armor, 2 ring
void hero_apply_scroll_target(int scroll_index, int item_ref); // identify / upgrade
bool item_needs_target(const Item& item);
bool item_scroll_needs_item(const Item& item);

int monster_at(int pos);                    // index or -1
bool passable_for_hero(int pos);
bool is_known_trap(int pos);

bn::string<48> item_name(const Item& item);
bn::string<64> item_desc(const Item& item);
int item_icon(const Item& item);
bool item_known(const Item& item);

int hero_accuracy();
int hero_evasion();
int hero_max_dr();
void hero_damage_range(int& lo, int& hi);
int xp_needed(int level);
int score();

// Actions resolve instantly; the game loop then calls end_hero_turn.
void end_hero_turn(int time_cost);
bool hero_is_hungry();

// ---------------------------------------------------------------------------
// Rendering (render.cpp)
// ---------------------------------------------------------------------------

namespace render
{
    void init();
    void set_zone(int zone);
    void refresh_map();
    void refresh_entities();           // create/destroy sprites to match visibility
    void refresh_hud();
    void frame();                      // update animations + bn::core::update
    void wait_frames(int frames);
    void snap_camera();

    void bump(int who, int target_pos); // who: -1 hero, else monster index
    void projectile(int from, int to, int fx_index);
    void float_text(int pos, const bn::string_view& text, int colour);
    void flash_cell(int pos, int fx_index, int frames);
    void monster_died(int index);
    void hide_world(bool hidden);
    bool animating();

    // camera override for look / target modes
    void set_cursor(int pos);           // -1 hides it
    void focus_camera(int pos);         // -1 follows the hero

    void show_messages(bool show);
}

// ---------------------------------------------------------------------------
// UI (ui.cpp)
// ---------------------------------------------------------------------------

namespace ui
{
    void title_screen();
    void game_loop();
}

// ---------------------------------------------------------------------------
// Save (save.cpp)
// ---------------------------------------------------------------------------

namespace save
{
    void init();
    bool exists();
    bool save_game();
    bool load_game();
    void erase();

    struct Rank
    {
        uint8_t cls, depth, level, won;
        uint32_t score;
        char cause[24];
    };

    constexpr int RANKS = 5;
    void add_rank(const Rank& r);
    int ranks(Rank* out);
}

}

#endif

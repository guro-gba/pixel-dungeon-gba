// Emberdeep - core game rules: turns, combat, monsters, items.

#include "emb.h"
#include "emb_gfx_ids.h"
#include "bn_memory.h"
#include "bn_string.h"

namespace emb
{

BN_DATA_EWRAM_BSS Game g;
BN_DATA_EWRAM_BSS Level levels[MAX_DEPTH + 1];
BN_DATA_EWRAM_BSS World world;

namespace
{

int iabs(int v) { return v < 0 ? -v : v; }
int imax(int a, int b) { return a > b ? a : b; }
int imin(int a, int b) { return a < b ? a : b; }

int chebyshev(int a, int b)
{
    return imax(iabs(cx(a) - cx(b)), iabs(cy(a) - cy(b)));
}

bool solid(int c)
{
    return ! (terrain_flags[lvl().terrain[c]] & TF_PASS);
}

bool is_door(int t)
{
    return t == T_DOOR || t == T_DOOR_OPEN;
}

// Diagonal steps may not cut wall corners or pass through door frames.
bool can_step(int from, int to)
{
    int dx = cx(to) - cx(from), dy = cy(to) - cy(from);

    if(dx && dy)
    {
        if(solid(cell(cx(from) + dx, cy(from))) || solid(cell(cx(from), cy(from) + dy)))
        {
            return false;
        }

        if(is_door(lvl().terrain[from]) || is_door(lvl().terrain[to]))
        {
            return false;
        }
    }

    return true;
}

bool monster_can_enter(const Monster& m, int c)
{
    int t = lvl().terrain[c];
    uint8_t f = terrain_flags[t];

    if(! (f & TF_PASS))
    {
        return false;
    }

    if(t == T_TRAP && ! (m.info().flags & MF_FLYING))
    {
        return false;
    }

    if(t == T_LIQUID && zone_of(g.depth) == 3 && ! (m.info().flags & (MF_FIRE | MF_FLYING)))
    {
        return false;
    }

    if(world.fire[c] && ! (m.info().flags & MF_FIRE))
    {
        return false;
    }

    return true;
}

int roll(int lo, int hi)
{
    return hi <= lo ? lo : rnd_range(lo, hi);
}

bool hit_roll(int acc, int eva)
{
    return rnd(acc + 1) >= rnd(eva + 1);
}

int ring_bonus(int type)
{
    const Item& r = g.hero.ring;

    if(r.kind == IK_RING && r.sub == type)
    {
        return r.lvl;
    }

    return 0;
}

int str_penalty(int req)
{
    int d = req - g.hero.str;
    return d > 0 ? d : 0;
}

void build_hero_distance_map()
{
    uint16_t* dist = world.dist_hero;

    for(int i = 0; i < N; ++i)
    {
        dist[i] = 0xFFFF;
    }

    uint16_t* queue = world.dist_tmp;
    int head = 0, tail = 0;
    queue[tail++] = g.hero.pos;
    dist[g.hero.pos] = 0;

    while(head < tail)
    {
        int c = queue[head++];
        int x = cx(c), y = cy(c);

        for(int dy = -1; dy <= 1; ++dy)
        {
            for(int dx = -1; dx <= 1; ++dx)
            {
                if(! dx && ! dy)
                {
                    continue;
                }

                int nx = x + dx, ny = y + dy;

                if(! inside(nx, ny))
                {
                    continue;
                }

                int nc = cell(nx, ny);

                if(dist[nc] != 0xFFFF || solid(nc) || ! can_step(c, nc))
                {
                    continue;
                }

                dist[nc] = uint16_t(dist[c] + 1);
                queue[tail++] = uint16_t(nc);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Field of view: recursive shadowcasting
// ---------------------------------------------------------------------------

bool opaque(int x, int y)
{
    if(! inside(x, y))
    {
        return true;
    }

    return terrain_flags[lvl().terrain[cell(x, y)]] & TF_OPAQUE;
}

struct Frac
{
    int n, d;

    Frac(int num, int den) : n(den < 0 ? -num : num), d(den < 0 ? -den : den) {}
};

bool lt(const Frac& a, const Frac& b)
{
    return a.n * b.d < b.n * a.d;
}

void cast_light(int ox, int oy, int row, Frac start, Frac end, int xx, int xy, int yx, int yy)
{
    if(lt(start, end))
    {
        return;
    }

    int r2 = VIEW_RADIUS * VIEW_RADIUS + VIEW_RADIUS;
    Frac new_start(0, 1);

    for(int j = row; j <= VIEW_RADIUS; ++j)
    {
        int dx = -j - 1, dy = -j;
        bool blocked = false;

        while(dx <= 0)
        {
            ++dx;
            int X = ox + dx * xx + dy * xy;
            int Y = oy + dx * yx + dy * yy;
            Frac l_slope(2 * dx - 1, 2 * dy + 1);
            Frac r_slope(2 * dx + 1, 2 * dy - 1);

            if(lt(start, r_slope))
            {
                continue;
            }

            if(lt(l_slope, end))
            {
                break;
            }

            if(dx * dx + dy * dy < r2 && inside(X, Y))
            {
                int c = cell(X, Y);
                world.visible[c] = 1;
                lvl().set_seen(c);
            }

            if(blocked)
            {
                if(opaque(X, Y))
                {
                    new_start = r_slope;
                    continue;
                }

                blocked = false;
                start = new_start;
            }
            else if(opaque(X, Y) && j < VIEW_RADIUS)
            {
                blocked = true;
                cast_light(ox, oy, j + 1, start, l_slope, xx, xy, yx, yy);
                new_start = r_slope;
            }
        }

        if(blocked)
        {
            break;
        }
    }
}

// ---------------------------------------------------------------------------
// Messages helpers
// ---------------------------------------------------------------------------

bn::string<64> cap_first(const bn::string_view& s)
{
    bn::string<64> out(s);

    if(! out.empty() && out[0] >= 'a' && out[0] <= 'z')
    {
        out[0] = char(out[0] - 'a' + 'A');
    }

    return out;
}

bn::string<64> the_monster(const Monster& m)
{
    bn::string<64> s;

    if(! (m.info().flags & MF_BOSS))
    {
        s.append("the ");
    }

    s.append(m.info().name);
    return s;
}

// ---------------------------------------------------------------------------
// Ground items
// ---------------------------------------------------------------------------

int ground_item_at(int pos)
{
    // last dropped item is on top
    int found = -1;

    for(int i = 0; i < MAX_GROUND; ++i)
    {
        const GroundItem& gi = lvl().items[i];

        if(gi.item.kind != IK_NONE && gi.pos == pos)
        {
            found = i;
        }
    }

    return found;
}

bool place_on_ground(int pos, const Item& item)
{
    for(GroundItem& gi : lvl().items)
    {
        if(gi.item.kind == IK_NONE)
        {
            gi.pos = uint16_t(pos);
            gi.item = item;
            return true;
        }
    }

    return false;
}

// Find a nearby cell an item can land on.
void drop_near(int pos, const Item& item)
{
    if(! solid(pos) && lvl().terrain[pos] != T_LIQUID)
    {
        place_on_ground(pos, item);
        return;
    }

    for(int r = 1; r <= 2; ++r)
    {
        for(int dy = -r; dy <= r; ++dy)
        {
            for(int dx = -r; dx <= r; ++dx)
            {
                int x = cx(pos) + dx, y = cy(pos) + dy;

                if(inside(x, y) && ! solid(cell(x, y)))
                {
                    place_on_ground(cell(x, y), item);
                    return;
                }
            }
        }
    }
}

bool stackable(const Item& a, const Item& b)
{
    if(a.kind != b.kind || a.sub != b.sub)
    {
        return false;
    }

    return a.kind == IK_POTION || a.kind == IK_SCROLL || a.kind == IK_FOOD || a.kind == IK_THROWN ||
           a.kind == IK_KEY;
}

// Returns true when the item was taken.
bool add_to_bag(const Item& item)
{
    Hero& h = g.hero;

    if(item.kind == IK_GOLD)
    {
        h.gold = uint16_t(imin(60000, h.gold + item.qty));
        return true;
    }

    for(Item& b : h.bag)
    {
        if(! b.empty() && stackable(b, item))
        {
            b.qty = uint16_t(b.qty + item.qty);
            return true;
        }
    }

    for(Item& b : h.bag)
    {
        if(b.empty())
        {
            b = item;
            return true;
        }
    }

    return false;
}

void consume_one(int bag_index)
{
    Item& it = g.hero.bag[bag_index];

    if(it.qty > 1)
    {
        --it.qty;
    }
    else
    {
        it = Item();

        if(g.hero.quick == bag_index)
        {
            g.hero.quick = 0xFF;
        }
    }
}

// ---------------------------------------------------------------------------
// Fire and gas
// ---------------------------------------------------------------------------

void ignite(int c)
{
    int t = lvl().terrain[c];

    if(t == T_LIQUID || (solid(c) && ! (terrain_flags[t] & TF_FLAMMABLE)))
    {
        return;
    }

    world.fire[c] = uint8_t((terrain_flags[t] & TF_FLAMMABLE) ? 4 : 2);
}

void release_gas(uint8_t* gas, int c, int amount)
{
    int x0 = cx(c), y0 = cy(c);

    for(int dy = -1; dy <= 1; ++dy)
    {
        for(int dx = -1; dx <= 1; ++dx)
        {
            int x = x0 + dx, y = y0 + dy;

            if(inside(x, y) && ! solid(cell(x, y)))
            {
                int v = gas[cell(x, y)] + amount;
                gas[cell(x, y)] = uint8_t(imin(v, 200));
            }
        }
    }
}

void diffuse(uint8_t* gas)
{
    uint16_t* tmp = world.dist_tmp;
    bool any = false;

    for(int i = 0; i < N; ++i)
    {
        if(gas[i])
        {
            any = true;
            break;
        }
    }

    if(! any)
    {
        return;
    }

    for(int c = 0; c < N; ++c)
    {
        if(solid(c) || (terrain_flags[lvl().terrain[c]] & TF_OPAQUE && lvl().terrain[c] != T_TALL_GRASS))
        {
            tmp[c] = 0;
            continue;
        }

        int sum = gas[c] * 2, cnt = 2;
        int x = cx(c), y = cy(c);
        static const int d4[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

        for(auto& d : d4)
        {
            int nx = x + d[0], ny = y + d[1];

            if(inside(nx, ny))
            {
                int nc = cell(nx, ny);

                if(! solid(nc) && ! (terrain_flags[lvl().terrain[nc]] & TF_OPAQUE && lvl().terrain[nc] != T_TALL_GRASS))
                {
                    sum += gas[nc];
                    ++cnt;
                }
            }
        }

        int v = sum / cnt;
        v = v > 2 ? v - 2 : 0;
        tmp[c] = uint16_t(v);
    }

    for(int c = 0; c < N; ++c)
    {
        gas[c] = uint8_t(tmp[c]);
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// Random numbers
// ---------------------------------------------------------------------------

uint32_t rnd_u32()
{
    uint32_t x = g.rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g.rng_state = x ? x : 0x9E3779B9u;
    return g.rng_state;
}

int rnd(int n)
{
    if(n <= 1)
    {
        return 0;
    }

    return int(rnd_u32() % uint32_t(n));
}

int rnd_range(int lo, int hi)
{
    return lo + rnd(hi - lo + 1);
}

bool chance(int percent)
{
    return rnd(100) < percent;
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------

int monster_at(int pos)
{
    for(int i = 0; i < MAX_MONS; ++i)
    {
        const Monster& m = lvl().mons[i];

        if(m.alive() && m.pos == pos)
        {
            return i;
        }
    }

    return -1;
}

bool passable_for_hero(int pos)
{
    return ! solid(pos);
}

bool is_known_trap(int pos)
{
    return lvl().terrain[pos] == T_TRAP;
}

bool hero_is_hungry()
{
    return g.hero.hunger >= HUNGRY;
}

int xp_needed(int level)
{
    return 10 + level * 10;
}

int hero_accuracy()
{
    const Hero& h = g.hero;
    int acc = 10 + h.level + ring_bonus(RI_ACCURACY) * 3;

    if(h.weapon.kind == IK_WEAPON)
    {
        const WeaponInfo& w = weapon_info[h.weapon.sub];
        acc += w.acc + h.weapon.lvl;
        acc -= str_penalty(w.str) * 3;
    }

    return imax(acc, 1);
}

int hero_evasion()
{
    const Hero& h = g.hero;
    int eva = 4 + h.level + ring_bonus(RI_EVASION) * 3;

    if(h.armor.kind == IK_ARMOR)
    {
        const ArmorInfo& a = armor_info[h.armor.sub];
        eva += a.eva - str_penalty(a.str) * 3;
    }

    if(h.invisible)
    {
        eva += 10;
    }

    return imax(eva, 0);
}

int hero_max_dr()
{
    const Hero& h = g.hero;

    if(h.armor.kind != IK_ARMOR)
    {
        return 0;
    }

    const ArmorInfo& a = armor_info[h.armor.sub];
    return imax(0, a.dr + h.armor.lvl - str_penalty(a.str));
}

void hero_damage_range(int& lo, int& hi)
{
    const Hero& h = g.hero;

    if(h.weapon.kind == IK_WEAPON)
    {
        const WeaponInfo& w = weapon_info[h.weapon.sub];
        lo = imax(1, w.dmin + h.weapon.lvl);
        hi = imax(lo, w.dmax + h.weapon.lvl * 2);
        int excess = h.str - w.str;

        if(excess > 0)
        {
            hi += excess;
        }
    }
    else
    {
        lo = 1;
        hi = 3 + imax(0, h.str - 10);
    }

    if(h.cls == HC_KNIGHT)
    {
        ++lo;
        ++hi;
    }
}

int score()
{
    return g.hero.gold + g.max_depth * 120 + g.hero.level * 60 + g.kills * 5 + (g.won ? 5000 : 0);
}

// ---------------------------------------------------------------------------
// Item naming
// ---------------------------------------------------------------------------

bool item_known(const Item& it)
{
    switch(it.kind)
    {
    case IK_POTION: return g.potion_known & (1 << it.sub);
    case IK_SCROLL: return g.scroll_known & (1 << it.sub);
    case IK_WAND: return g.wand_known & (1 << it.sub);
    case IK_RING: return g.ring_known & (1 << it.sub);
    default: return true;
    }
}

int item_icon(const Item& it)
{
    switch(it.kind)
    {
    case IK_WEAPON:
    {
        static const int icons[WP_COUNT] = { gfx::ITEM_DAGGER, gfx::ITEM_STAFF, gfx::ITEM_SWORD, gfx::ITEM_MACE,
                                             gfx::ITEM_SPEAR, gfx::ITEM_AXE, gfx::ITEM_GREATSWORD };
        return icons[it.sub];
    }
    case IK_ARMOR:
        return gfx::ITEM_ROBE + it.sub;
    case IK_POTION:
        return gfx::ITEM_POTION0 + g.potion_look[it.sub];
    case IK_SCROLL:
        return gfx::ITEM_SCROLL0 + g.scroll_look[it.sub];
    case IK_WAND:
        return gfx::ITEM_WAND0 + g.wand_look[it.sub];
    case IK_RING:
        return gfx::ITEM_RING0 + g.ring_look[it.sub];
    case IK_FOOD:
        return it.sub == FO_RATION ? gfx::ITEM_RATION : gfx::ITEM_MEAT;
    case IK_THROWN:
        return it.sub == TH_DART ? gfx::ITEM_DART : gfx::ITEM_KNIFE;
    case IK_GOLD:
        return gfx::ITEM_GOLD;
    case IK_KEY:
        return gfx::ITEM_KEY;
    case IK_HEART:
        return gfx::ITEM_HEART;
    default:
        return gfx::ITEM_SEED;
    }
}

namespace
{

void append_level(bn::string<48>& s, int lvl)
{
    if(lvl > 0)
    {
        s.append('+');
    }

    if(lvl != 0)
    {
        s.append(bn::to_string<8>(lvl));
        s.append(' ');
    }
}

}

bn::string<48> item_name(const Item& it)
{
    bn::string<48> s;
    bool lvl_known = it.flags & IF_KNOWN;

    switch(it.kind)
    {
    case IK_WEAPON:
        if(lvl_known)
        {
            append_level(s, it.lvl);
        }

        s.append(weapon_info[it.sub].name);
        break;

    case IK_ARMOR:
        if(lvl_known)
        {
            append_level(s, it.lvl);
        }

        s.append(armor_info[it.sub].name);
        break;

    case IK_POTION:
        if(it.qty > 1)
        {
            s.append(bn::to_string<8>(it.qty));
            s.append(' ');
        }

        if(item_known(it))
        {
            s.append(it.qty > 1 ? "Potions of " : "Potion of ");
            s.append(potion_names[it.sub]);
        }
        else
        {
            s.append(potion_colours[g.potion_look[it.sub]]);
            s.append(it.qty > 1 ? " potions" : " potion");
        }
        break;

    case IK_SCROLL:
        if(it.qty > 1)
        {
            s.append(bn::to_string<8>(it.qty));
            s.append(' ');
        }

        if(item_known(it))
        {
            s.append(it.qty > 1 ? "Scrolls of " : "Scroll of ");
            s.append(scroll_names[it.sub]);
        }
        else
        {
            s.append(it.qty > 1 ? "scrolls \"" : "scroll \"");
            s.append(scroll_runes[g.scroll_look[it.sub]]);
            s.append('"');
        }
        break;

    case IK_WAND:
        if(item_known(it))
        {
            s.append("Wand of ");
            s.append(wand_names[it.sub]);

            if(lvl_known)
            {
                s.append(" (");
                s.append(bn::to_string<4>(it.charges));
                s.append('/');
                s.append(bn::to_string<4>(it.max_charges));
                s.append(')');
            }
        }
        else
        {
            s.append(wand_woods[g.wand_look[it.sub]]);
            s.append(" wand");
        }
        break;

    case IK_RING:
        if(item_known(it))
        {
            s.append("Ring of ");
            s.append(ring_names[it.sub]);

            if(lvl_known)
            {
                s.append(' ');
                s.append(it.lvl >= 0 ? "+" : "");
                s.append(bn::to_string<4>(it.lvl));
            }
        }
        else
        {
            s.append(ring_gems[g.ring_look[it.sub]]);
            s.append(" ring");
        }
        break;

    case IK_FOOD:
        if(it.qty > 1)
        {
            s.append(bn::to_string<8>(it.qty));
            s.append(' ');
        }

        s.append(it.sub == FO_RATION ? (it.qty > 1 ? "Rations" : "Ration") : "Raw meat");
        break;

    case IK_THROWN:
        s.append(it.sub == TH_DART ? "Darts" : "Throwing knives");
        s.append(" x");
        s.append(bn::to_string<8>(it.qty));
        break;

    case IK_GOLD:
        s.append(bn::to_string<8>(it.qty));
        s.append(" gold");
        break;

    case IK_KEY:
        s.append(it.qty > 1 ? "Vault keys" : "Vault key");
        break;

    case IK_HEART:
        s.append("Ember Heart");
        break;

    default:
        break;
    }

    if((it.flags & IF_CURSED) && lvl_known)
    {
        s.append(" (cursed)");
    }

    return s;
}

bn::string<64> item_desc(const Item& it)
{
    bn::string<64> s;

    switch(it.kind)
    {
    case IK_WEAPON:
    {
        const WeaponInfo& w = weapon_info[it.sub];
        s.append("Dmg ");
        int lv = (it.flags & IF_KNOWN) ? it.lvl : 0;
        s.append(bn::to_string<4>(imax(1, w.dmin + lv)));
        s.append('-');
        s.append(bn::to_string<4>(w.dmax + lv * 2));
        s.append("  Str ");
        s.append(bn::to_string<4>(w.str));

        if(! (it.flags & IF_KNOWN))
        {
            s.append("  ?");
        }
        break;
    }
    case IK_ARMOR:
    {
        const ArmorInfo& a = armor_info[it.sub];
        s.append("Armor ");
        int lv = (it.flags & IF_KNOWN) ? it.lvl : 0;
        s.append(bn::to_string<4>(imax(0, a.dr + lv)));
        s.append("  Str ");
        s.append(bn::to_string<4>(a.str));

        if(! (it.flags & IF_KNOWN))
        {
            s.append("  ?");
        }
        break;
    }
    case IK_POTION:
        s.append(item_known(it) ? "A known brew." : "Drink or throw to learn.");
        break;
    case IK_SCROLL:
        s.append(item_known(it) ? "A known incantation." : "Read it to learn its power.");
        break;
    case IK_WAND:
        s.append(item_known(it) ? "Zap it at a target." : "Zap it to find out.");
        break;
    case IK_RING:
        s.append("Wear it for a lasting effect.");
        break;
    case IK_FOOD:
        s.append(it.sub == FO_RATION ? "Keeps hunger at bay." : "Better than starving.");
        break;
    case IK_THROWN:
        s.append(it.sub == TH_DART ? "Thrown: 2-5 damage." : "Thrown: 3-8 damage.");
        break;
    case IK_KEY:
        s.append("Opens a vault on depth ");
        s.append(bn::to_string<4>(it.sub));
        break;
    case IK_HEART:
        s.append("Warm to the touch.");
        break;
    default:
        break;
    }

    return s;
}

bool item_needs_target(const Item& it)
{
    return it.kind == IK_WAND;
}

bool item_scroll_needs_item(const Item& it)
{
    return it.kind == IK_SCROLL && item_known(it) && (it.sub == SC_UPGRADE || it.sub == SC_IDENTIFY);
}

// ---------------------------------------------------------------------------
// Hero damage / xp
// ---------------------------------------------------------------------------

namespace
{

void damage_hero(int dmg, const char* cause)
{
    Hero& h = g.hero;

    if(dmg <= 0)
    {
        render::float_text(h.pos, "0", TC_GREY);
        return;
    }

    h.hp = int16_t(h.hp - dmg);
    render::float_text(h.pos, bn::to_string<8>(-dmg), TC_RED);

    if(h.hp <= 0 && ! g.dead)
    {
        h.hp = 0;
        g.dead = 1;
        bn::string<24> c;

        for(int i = 0; cause[i] && c.size() < 23; ++i)
        {
            c.push_back(cause[i]);
        }

        bn::memory::clear(24, g.death_cause[0]);

        for(int i = 0; i < c.size(); ++i)
        {
            g.death_cause[i] = c[i];
        }

        msg("You die...", TC_RED);
    }
}

void gain_xp(int amount)
{
    Hero& h = g.hero;
    h.xp = int16_t(h.xp + amount);

    while(h.xp >= xp_needed(h.level) && h.level < 30)
    {
        h.xp = int16_t(h.xp - xp_needed(h.level));
        ++h.level;
        int gain = h.cls == HC_KNIGHT ? 6 : 4;
        h.max_hp = int16_t(h.max_hp + gain);
        h.hp = int16_t(imin(h.max_hp, h.hp + gain + h.max_hp / 5));
        bn::string<64> s("Welcome to level ");
        s.append(bn::to_string<4>(h.level));
        s.append('!');
        msg(s, TC_YELLOW);
        render::float_text(h.pos, "LEVEL UP", TC_YELLOW);
    }
}

void kill_monster(int mi, bool by_hero)
{
    Monster& m = lvl().mons[mi];
    const MonsterInfo& info = m.info();

    if(world.visible[m.pos])
    {
        bn::string<64> s = cap_first(the_monster(m));
        s.append(info.flags & MF_BOSS ? " is destroyed!" : " dies.");
        msg(s, info.flags & MF_BOSS ? TC_YELLOW : TC_WHITE);
    }

    if(by_hero)
    {
        gain_xp(info.xp);
        ++g.kills;
    }

    int pos = m.pos;

    if(m.loot)
    {
        Item gold;
        gold.kind = IK_GOLD;
        gold.qty = m.loot;
        drop_near(pos, gold);
    }

    if(info.flags & MF_BOSS)
    {
        if(g.depth == MAX_DEPTH)
        {
            Item heart;
            heart.kind = IK_HEART;
            heart.qty = 1;
            heart.flags = IF_KNOWN;
            drop_near(pos, heart);
            msg("The Ember Heart falls to the ground!", TC_ORANGE);
        }
        else
        {
            lvl().terrain[lvl().exit] = T_STAIRS_DOWN;
            msg("A stairway down is revealed.", TC_YELLOW);
            Item up;
            up.kind = IK_SCROLL;
            up.sub = SC_UPGRADE;
            up.qty = 1;
            drop_near(pos, up);
        }

        lvl().boss_alive = 0;
    }
    else if(chance(m.type == M_RAT || m.type == M_KOBOLD ? 12 : 9))
    {
        Item it;
        it.kind = IK_FOOD;
        it.sub = FO_MEAT;
        it.qty = 1;
        drop_near(pos, it);
    }
    else if(chance(12))
    {
        drop_near(pos, random_item(g.depth));
    }

    render::monster_died(mi);
    m.type = M_NONE;
}

void damage_monster(int mi, int dmg, bool by_hero)
{
    Monster& m = lvl().mons[mi];

    if(! m.alive())
    {
        return;
    }

    if(dmg < 0)
    {
        dmg = 0;
    }

    m.hp = int16_t(m.hp - dmg);

    if(world.visible[m.pos])
    {
        render::float_text(m.pos, bn::to_string<8>(-dmg), dmg ? TC_ORANGE : TC_GREY);
    }

    if(m.state == MS_SLEEP || m.state == MS_WANDER)
    {
        m.state = MS_HUNT;
        m.target = g.hero.pos;
    }

    if(m.hp <= 0)
    {
        kill_monster(mi, by_hero);
        return;
    }

    // Slimes divide when struck.
    if((m.info().flags & MF_SPLIT) && m.hp >= 4 && dmg > 0)
    {
        int alive = 0;

        for(const Monster& o : lvl().mons)
        {
            alive += o.alive() && o.type == M_SLIME;
        }

        if(alive < 8)
        {
            for(int k = 0; k < 8; ++k)
            {
                int nx = cx(m.pos) + rnd_range(-1, 1), ny = cy(m.pos) + rnd_range(-1, 1);

                if(! inside(nx, ny))
                {
                    continue;
                }

                int nc = cell(nx, ny);

                if(nc == m.pos || nc == g.hero.pos || monster_at(nc) >= 0 || ! monster_can_enter(m, nc))
                {
                    continue;
                }

                for(Monster& o : lvl().mons)
                {
                    if(! o.alive())
                    {
                        int half = m.hp / 2;
                        m.hp = int16_t(m.hp - half);
                        o = make_monster(M_SLIME, nc, g.depth);
                        o.hp = int16_t(half);
                        o.state = MS_HUNT;
                        o.target = g.hero.pos;
                        msg("The slime splits!");
                        break;
                    }
                }

                break;
            }
        }
    }
}

int monster_damage_after_armor(int dmg)
{
    return dmg - rnd(hero_max_dr() + 1);
}

void hero_attack(int mi)
{
    Monster& m = lvl().mons[mi];
    render::bump(-1, m.pos);
    bool unaware = m.state == MS_SLEEP || m.state == MS_WANDER;

    if(unaware || hit_roll(hero_accuracy(), m.info().eva))
    {
        int lo, hi;
        hero_damage_range(lo, hi);
        int dmg = roll(lo, hi);

        if(unaware && (g.hero.cls == HC_ROGUE || g.hero.weapon.sub == WP_DAGGER))
        {
            dmg = dmg * 2;
            msg("A sneak attack!", TC_YELLOW);
        }

        dmg -= rnd(m.info().dr + 1);
        render::flash_cell(m.pos, gfx::FX_HIT, 6);
        damage_monster(mi, imax(dmg, 1), true);
    }
    else
    {
        render::float_text(m.pos, "miss", TC_GREY);
    }

    if(g.hero.invisible)
    {
        g.hero.invisible = 0;
        msg("You become visible again.");
    }
}

void apply_monster_hit_effects(Monster& m, int dmg)
{
    Hero& h = g.hero;
    const MonsterInfo& info = m.info();

    if((info.flags & MF_POISON) && chance(50))
    {
        h.poison = uint8_t(imin(30, h.poison + rnd_range(3, 6)));
        msg("You are poisoned!", TC_GREEN);
    }

    if((info.flags & MF_FIRE) && chance(30) && lvl().terrain[h.pos] != T_LIQUID)
    {
        h.burning = 5;
        msg("You catch fire!", TC_ORANGE);
    }

    if((info.flags & MF_DRAIN) && dmg > 0)
    {
        m.hp = int16_t(imin(m.max_hp, m.hp + dmg / 2 + 1));
    }

    if((info.flags & MF_STEAL) && h.gold > 0 && chance(60))
    {
        int steal = imin(h.gold, rnd_range(10, 30) + g.depth * 3);
        h.gold = uint16_t(h.gold - steal);
        m.loot = uint16_t(m.loot + steal);
        m.state = MS_FLEE;
        m.fear = 255;
        bn::string<64> s = cap_first(the_monster(m));
        s.append(" grabs ");
        s.append(bn::to_string<8>(steal));
        s.append(" gold and runs!");
        msg(s, TC_YELLOW);
    }
}

void monster_melee(int mi)
{
    Monster& m = lvl().mons[mi];
    const MonsterInfo& info = m.info();
    render::bump(mi, g.hero.pos);

    if(hit_roll(info.acc, hero_evasion()))
    {
        int dmg = imax(0, monster_damage_after_armor(roll(info.dmin, info.dmax)));
        damage_hero(dmg, info.name);

        if(dmg > 0 && ! g.dead)
        {
            apply_monster_hit_effects(m, dmg);
        }
    }
    else
    {
        render::float_text(g.hero.pos, "dodge", TC_GREY);
    }
}

// Cells along a line from a to b (excluding a), stopping at solid terrain.
int trace(int a, int b, uint16_t* out, int max_len, bool stop_at_target)
{
    int x0 = cx(a), y0 = cy(a), x1 = cx(b), y1 = cy(b);
    int dx = iabs(x1 - x0), dy = -iabs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int n = 0;
    int x = x0, y = y0;

    if(a == b)
    {
        return 0;
    }

    while(n < max_len)
    {
        int e2 = 2 * err;

        if(e2 >= dy)
        {
            err += dy;
            x += sx;
        }

        if(e2 <= dx)
        {
            err += dx;
            y += sy;
        }

        if(! inside(x, y))
        {
            break;
        }

        int c = cell(x, y);

        if(solid(c) || (terrain_flags[lvl().terrain[c]] & TF_OPAQUE && lvl().terrain[c] != T_TALL_GRASS))
        {
            break;
        }

        out[n++] = uint16_t(c);

        if(stop_at_target && c == b)
        {
            break;
        }

        if(c != a && (monster_at(c) >= 0 || c == g.hero.pos))
        {
            break;
        }
    }

    return n;
}

bool clear_shot(int from, int to)
{
    uint16_t path[32];
    int n = trace(from, to, path, 32, true);
    return n > 0 && path[n - 1] == to;
}

void monster_ranged(int mi)
{
    Monster& m = lvl().mons[mi];
    const MonsterInfo& info = m.info();
    render::projectile(m.pos, g.hero.pos, info.bolt);

    if(hit_roll(info.acc, hero_evasion()))
    {
        int dmg = imax(0, monster_damage_after_armor(roll(info.rdmin, info.rdmax)));
        damage_hero(dmg, info.name);

        if((info.flags & MF_FIRE) && ! g.dead && lvl().terrain[g.hero.pos] != T_LIQUID)
        {
            g.hero.burning = 4;
            ignite(g.hero.pos);
        }
    }
    else
    {
        render::float_text(g.hero.pos, "dodge", TC_GREY);
    }

    m.cooldown = 2;
}

bool monster_sees_hero(const Monster& m)
{
    if(! world.visible[m.pos])
    {
        return false;
    }

    if(g.hero.invisible)
    {
        return chebyshev(m.pos, g.hero.pos) <= 1 && chance(50);
    }

    return true;
}

bool step_monster(Monster& m, int to)
{
    if(to == g.hero.pos || monster_at(to) >= 0 || ! monster_can_enter(m, to) || ! can_step(m.pos, to))
    {
        return false;
    }

    if(lvl().terrain[to] == T_DOOR)
    {
        lvl().terrain[to] = T_DOOR_OPEN;
    }

    if(lvl().terrain[to] == T_TALL_GRASS)
    {
        lvl().terrain[to] = T_GRASS;
    }

    m.pos = uint16_t(to);
    return true;
}

bool step_toward_hero(Monster& m, bool away)
{
    int best = -1;
    int best_d = away ? -1 : int(world.dist_hero[m.pos]);
    int x = cx(m.pos), y = cy(m.pos);

    for(int k = 0; k < 8; ++k)
    {
        static const int d8[8][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1} };
        int j = (k + rnd(8)) & 7;
        int nx = x + d8[j][0], ny = y + d8[j][1];

        if(! inside(nx, ny))
        {
            continue;
        }

        int nc = cell(nx, ny);
        int d = world.dist_hero[nc];

        if(d == 0xFFFF || nc == g.hero.pos || monster_at(nc) >= 0 || ! monster_can_enter(m, nc) ||
           ! can_step(m.pos, nc))
        {
            continue;
        }

        if(away ? d > best_d : d < best_d)
        {
            best_d = d;
            best = nc;
        }
    }

    if(best >= 0)
    {
        return step_monster(m, best);
    }

    return false;
}

bool step_greedy(Monster& m, int target)
{
    int tx = cx(target), ty = cy(target);
    int x = cx(m.pos), y = cy(m.pos);
    int dx = tx > x ? 1 : tx < x ? -1 : 0;
    int dy = ty > y ? 1 : ty < y ? -1 : 0;
    int options[3][2] = { {dx, dy}, {dx, 0}, {0, dy} };

    for(auto& o : options)
    {
        if(! o[0] && ! o[1])
        {
            continue;
        }

        int nx = x + o[0], ny = y + o[1];

        if(inside(nx, ny) && step_monster(m, cell(nx, ny)))
        {
            return true;
        }
    }

    // random sidestep
    for(int k = 0; k < 3; ++k)
    {
        int nx = x + rnd_range(-1, 1), ny = y + rnd_range(-1, 1);

        if(inside(nx, ny) && cell(nx, ny) != m.pos && step_monster(m, cell(nx, ny)))
        {
            return true;
        }
    }

    return false;
}

int random_floor_cell(bool out_of_view)
{
    for(int attempt = 0; attempt < 200; ++attempt)
    {
        int c = rnd(N);
        int t = lvl().terrain[c];

        if(! (terrain_flags[t] & TF_PASS) || (terrain_flags[t] & TF_AVOID) || t == T_LIQUID)
        {
            continue;
        }

        if(monster_at(c) >= 0 || c == g.hero.pos)
        {
            continue;
        }

        if(out_of_view && (world.visible[c] || chebyshev(c, g.hero.pos) < 8))
        {
            continue;
        }

        return c;
    }

    return -1;
}

int free_adjacent(int pos)
{
    for(int k = 0; k < 16; ++k)
    {
        int nx = cx(pos) + rnd_range(-1, 1), ny = cy(pos) + rnd_range(-1, 1);

        if(! inside(nx, ny))
        {
            continue;
        }

        int c = cell(nx, ny);

        if(c != pos && c != g.hero.pos && ! solid(c) && monster_at(c) < 0 && lvl().terrain[c] != T_LIQUID)
        {
            return c;
        }
    }

    return -1;
}

void summon(Monster& boss, int type)
{
    int alive = 0;

    for(const Monster& o : lvl().mons)
    {
        alive += o.alive();
    }

    if(alive >= 10)
    {
        return;
    }

    int c = free_adjacent(boss.pos);

    if(c < 0)
    {
        return;
    }

    for(Monster& o : lvl().mons)
    {
        if(! o.alive())
        {
            o = make_monster(type, c, g.depth);
            o.state = MS_HUNT;
            o.target = g.hero.pos;

            if(world.visible[boss.pos])
            {
                bn::string<64> s = cap_first(the_monster(boss));
                s.append(type == M_SLIME ? " sheds a slime!" : " raises the dead!");
                msg(s, TC_RED);
            }

            break;
        }
    }
}

void monster_act(int mi)
{
    Monster& m = lvl().mons[mi];
    const MonsterInfo& info = m.info();

    if(m.frozen)
    {
        return;
    }

    if(m.cooldown)
    {
        --m.cooldown;
    }

    bool sees = monster_sees_hero(m);
    int dist = chebyshev(m.pos, g.hero.pos);

    switch(m.state)
    {
    case MS_SLEEP:
    {
        if(sees)
        {
            int wake = g.hero.cls == HC_ROGUE ? 10 : 20;
            wake -= ring_bonus(RI_SHADOWS) * 5;

            if(dist <= 2)
            {
                wake *= 2;
            }

            if(info.flags & MF_BOSS)
            {
                wake = 100;
            }

            if(chance(imax(wake, 3)))
            {
                m.state = MS_HUNT;
                m.target = g.hero.pos;
                m.alerted = 30;

                if(info.flags & MF_BOSS)
                {
                    bn::string<64> s = cap_first(the_monster(m));
                    s.append(" awakens!");
                    msg(s, TC_RED);
                }
            }
        }
        return;
    }

    case MS_WANDER:
    {
        if(sees && chance(g.hero.cls == HC_ROGUE ? 35 : 55))
        {
            m.state = MS_HUNT;
            m.target = g.hero.pos;
            m.alerted = 30;
            return;
        }

        if(m.pos == m.target || chance(3))
        {
            int c = random_floor_cell(false);

            if(c >= 0)
            {
                m.target = uint16_t(c);
            }
        }

        if(! step_greedy(m, m.target))
        {
            int c = random_floor_cell(false);

            if(c >= 0)
            {
                m.target = uint16_t(c);
            }
        }
        return;
    }

    case MS_FLEE:
    {
        if(m.fear != 255 && m.fear)
        {
            --m.fear;
        }

        if(m.fear == 0)
        {
            m.state = MS_HUNT;
            return;
        }

        if(! step_toward_hero(m, true) && dist <= 1 && can_step(m.pos, g.hero.pos))
        {
            monster_melee(mi);  // cornered
        }
        return;
    }

    case MS_HUNT:
    default:
        break;
    }

    if(sees)
    {
        m.target = g.hero.pos;
    }

    // Boss and caster specials.
    if(sees && (info.flags & MF_SUMMON) && m.cooldown == 0 && chance(35))
    {
        summon(m, m.type == M_SLIME_KING ? M_SLIME : M_SKELETON);
        m.cooldown = m.type == M_SLIME_KING ? 6 : 9;
        return;
    }

    if((info.flags & MF_BLINK) && sees && chance(15))
    {
        int c = -1;

        if(dist > 2)
        {
            c = free_adjacent(g.hero.pos);
        }
        else if(m.type == M_LICH)
        {
            c = random_floor_cell(false);
        }

        if(c >= 0 && world.visible[c])
        {
            render::flash_cell(m.pos, gfx::FX_BOLT2, 6);
            m.pos = uint16_t(c);
            return;
        }
    }

    if(dist <= 1 && can_step(m.pos, g.hero.pos))
    {
        if((info.flags & MF_ERRATIC) && chance(30))
        {
            step_greedy(m, cell(cx(m.pos) + rnd_range(-1, 1), cy(m.pos) + rnd_range(-1, 1)));
            return;
        }

        monster_melee(mi);
        return;
    }

    if((info.flags & MF_RANGED) && sees && dist <= 7 && m.cooldown == 0 && chance(65) &&
       clear_shot(m.pos, g.hero.pos))
    {
        monster_ranged(mi);
        return;
    }

    if((info.flags & MF_ERRATIC) && chance(35))
    {
        step_greedy(m, cell(imin(W - 1, imax(0, cx(m.pos) + rnd_range(-2, 2))),
                            imin(H - 1, imax(0, cy(m.pos) + rnd_range(-2, 2)))));
        return;
    }

    if(sees || world.dist_hero[m.pos] < 12)
    {
        if(! step_toward_hero(m, false))
        {
            step_greedy(m, m.target);
        }
    }
    else if(m.pos != m.target)
    {
        step_greedy(m, m.target);
    }
    else
    {
        m.state = MS_WANDER;
    }
}

// ---------------------------------------------------------------------------
// Traps
// ---------------------------------------------------------------------------

void teleport_hero()
{
    int c = random_floor_cell(false);

    if(c >= 0)
    {
        render::flash_cell(g.hero.pos, gfx::FX_BOLT2, 8);
        g.hero.pos = uint16_t(c);
        msg("You are whisked away!", TC_CYAN);
        compute_fov();
        render::snap_camera();
    }
}

void trigger_trap(int pos)
{
    Level& L = lvl();
    int kind = L.trap[pos];
    L.terrain[pos] = T_TRAP_USED;

    switch(kind)
    {
    case TRAP_SPIKE:
        msg("Spikes shoot up from the floor!", TC_RED);
        damage_hero(rnd_range(2, 5) + g.depth * 2 / 3, "a spike trap");
        break;
    case TRAP_FIRE:
        msg("Flames erupt around you!", TC_ORANGE);

        for(int dy = -1; dy <= 1; ++dy)
        {
            for(int dx = -1; dx <= 1; ++dx)
            {
                int x = cx(pos) + dx, y = cy(pos) + dy;

                if(inside(x, y))
                {
                    ignite(cell(x, y));
                }
            }
        }

        g.hero.burning = 5;
        break;
    case TRAP_TOXIC:
        msg("A cloud of foul gas bursts out!", TC_GREEN);
        release_gas(world.gas_toxic, pos, 90);
        break;
    case TRAP_ALARM:
        msg("A shrill alarm rings out!", TC_YELLOW);

        for(Monster& m : L.mons)
        {
            if(m.alive() && m.state != MS_FLEE)
            {
                m.state = MS_HUNT;
                m.target = uint16_t(pos);
            }
        }
        break;
    case TRAP_TELEPORT:
        teleport_hero();
        break;
    case TRAP_PARALYSIS:
        msg("A cloud of pink spores bursts out!", TC_CYAN);
        release_gas(world.gas_para, pos, 70);
        break;
    default:
        break;
    }
}

void reveal_secret(int c)
{
    Level& L = lvl();

    if(L.terrain[c] == T_SECRET_DOOR)
    {
        L.terrain[c] = T_DOOR;
        msg("You found a hidden door!", TC_CYAN);
    }
    else if(L.terrain[c] == T_TRAP_HIDDEN)
    {
        L.terrain[c] = T_TRAP;
        msg("You found a hidden trap!", TC_CYAN);
    }
}

void search_around(int percent)
{
    int x0 = cx(g.hero.pos), y0 = cy(g.hero.pos);

    for(int dy = -1; dy <= 1; ++dy)
    {
        for(int dx = -1; dx <= 1; ++dx)
        {
            int x = x0 + dx, y = y0 + dy;

            if(inside(x, y) && (terrain_flags[lvl().terrain[cell(x, y)]] & TF_SECRET) && chance(percent))
            {
                reveal_secret(cell(x, y));
            }
        }
    }
}

// ---------------------------------------------------------------------------
// World tick (every 10 time units)
// ---------------------------------------------------------------------------

void identify_equipment_check()
{
    Hero& h = g.hero;
    bool unknown = (h.weapon.kind && ! (h.weapon.flags & IF_KNOWN)) ||
                   (h.armor.kind && ! (h.armor.flags & IF_KNOWN)) || (h.ring.kind && ! (h.ring.flags & IF_KNOWN));

    if(! unknown)
    {
        h.equip_turns = 0;
        return;
    }

    if(++h.equip_turns < 40)
    {
        return;
    }

    h.equip_turns = 0;
    Item* slots[3] = { &h.weapon, &h.armor, &h.ring };

    for(Item* it : slots)
    {
        if(it->kind && ! (it->flags & IF_KNOWN))
        {
            it->flags |= IF_KNOWN;

            if(it->kind == IK_RING)
            {
                g.ring_known |= uint8_t(1 << it->sub);
            }

            bn::string<64> s("You know your ");
            s.append(item_name(*it));
            s.append(" well now.");
            msg(s, TC_CYAN);
        }
    }
}

void spawn_check()
{
    Level& L = lvl();

    if(is_boss_depth(g.depth))
    {
        return;
    }

    if(++L.spawn_timer < 80)
    {
        return;
    }

    L.spawn_timer = 0;
    int alive = 0;

    for(const Monster& m : L.mons)
    {
        alive += m.alive();
    }

    if(alive >= 9)
    {
        return;
    }

    int c = random_floor_cell(true);

    if(c < 0)
    {
        return;
    }

    for(Monster& m : L.mons)
    {
        if(! m.alive())
        {
            m = make_monster(random_monster_type(g.depth), c, g.depth);
            m.state = MS_WANDER;
            m.target = g.hero.pos;
            break;
        }
    }
}

void world_tick()
{
    Hero& h = g.hero;
    Level& L = lvl();

    // hunger
    if(h.hunger < 2000)
    {
        ++h.hunger;
    }

    if(h.hunger == HUNGRY)
    {
        msg("You are hungry.", TC_YELLOW);
    }
    else if(h.hunger == STARVING)
    {
        msg("You are starving!", TC_RED);
    }

    if(h.hunger >= STARVING && (g.turns % 4) == 0)
    {
        damage_hero(1, "starvation");
    }

    // regeneration
    if(h.hunger < STARVING && h.hp < h.max_hp && ! h.poison)
    {
        int interval = imax(2, 11 - h.level / 2 - ring_bonus(RI_VITALITY) * 2);

        if(++h.regen_acc >= interval)
        {
            h.regen_acc = 0;
            ++h.hp;
        }
    }

    if(h.poison)
    {
        --h.poison;
        damage_hero(1 + g.depth / 8, "poison");
    }

    if(h.burning)
    {
        if(L.terrain[h.pos] == T_LIQUID && zone_of(g.depth) != 3)
        {
            h.burning = 0;
        }
        else
        {
            --h.burning;
            damage_hero(rnd_range(1, 3) + g.depth / 4, "burning");

            if(terrain_flags[L.terrain[h.pos]] & TF_FLAMMABLE)
            {
                ignite(h.pos);
            }
        }
    }

    if(h.haste && ! --h.haste)
    {
        msg("You slow down.");
    }

    if(h.invisible && ! --h.invisible)
    {
        msg("You are visible again.");
    }

    if(h.mindsight && ! --h.mindsight)
    {
        msg("Your senses dull.");
    }

    identify_equipment_check();

    // wand recharge
    int period = h.cls == HC_MAGE ? 18 : 30;

    for(Item& it : h.bag)
    {
        if(it.kind == IK_WAND && it.charges < it.max_charges && (g.turns % uint32_t(imax(8, period - it.lvl * 3))) == 0)
        {
            ++it.charges;
        }
    }

    // monsters
    for(int i = 0; i < MAX_MONS; ++i)
    {
        Monster& m = L.mons[i];

        if(! m.alive())
        {
            continue;
        }

        if(m.alerted)
        {
            --m.alerted;
        }

        if(m.frozen)
        {
            --m.frozen;
        }

        if(m.poison)
        {
            --m.poison;
            damage_monster(i, 1 + g.depth / 6, true);
        }

        if(m.alive() && m.burning)
        {
            --m.burning;

            if(! (m.info().flags & MF_FIRE))
            {
                damage_monster(i, rnd_range(1, 3) + g.depth / 4, true);
            }
        }
    }

    // fire
    bool any_fire = false;

    for(int c = 0; c < N; ++c)
    {
        if(! world.fire[c])
        {
            continue;
        }

        any_fire = true;

        if(c == h.pos && lvl().terrain[c] != T_LIQUID)
        {
            h.burning = uint8_t(imax(h.burning, 3));
        }

        int mi = monster_at(c);

        if(mi >= 0 && ! (L.mons[mi].info().flags & MF_FIRE))
        {
            L.mons[mi].burning = 4;
        }

        int x = cx(c), y = cy(c);
        static const int d4[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

        for(auto& d : d4)
        {
            int nx = x + d[0], ny = y + d[1];

            if(inside(nx, ny))
            {
                int nc = cell(nx, ny);

                if(! world.fire[nc] && (terrain_flags[L.terrain[nc]] & TF_FLAMMABLE) && chance(35))
                {
                    world.fire[nc] = 5;  // newly lit cells skip this pass
                }
            }
        }

        if(--world.fire[c] == 0)
        {
            int t = L.terrain[c];

            if(terrain_flags[t] & TF_FLAMMABLE)
            {
                L.terrain[c] = T_EMBERS;
            }

            // scrolls burn
            for(GroundItem& gi : L.items)
            {
                if(gi.item.kind == IK_SCROLL && gi.pos == c)
                {
                    gi.item = Item();
                }
            }
        }
    }

    (void) any_fire;

    // gases
    diffuse(world.gas_toxic);
    diffuse(world.gas_para);

    if(world.gas_toxic[h.pos])
    {
        damage_hero(1 + g.depth / 5, "foul gas");
    }

    if(world.gas_para[h.pos] > 4)
    {
        if(! h.paralysed)
        {
            msg("You are paralysed!", TC_CYAN);
        }

        h.paralysed = uint8_t(imax(h.paralysed, 3));
    }

    for(int i = 0; i < MAX_MONS; ++i)
    {
        Monster& m = L.mons[i];

        if(! m.alive())
        {
            continue;
        }

        if(world.gas_toxic[m.pos] && ! (m.info().flags & MF_UNDEAD))
        {
            damage_monster(i, 1 + g.depth / 5, true);
        }

        if(m.alive() && world.gas_para[m.pos] > 4)
        {
            m.frozen = uint8_t(imax(m.frozen, 3));
        }
    }

    spawn_check();
}

void close_doors()
{
    Level& L = lvl();

    for(int c = 0; c < N; ++c)
    {
        if(L.terrain[c] == T_DOOR_OPEN && c != g.hero.pos && monster_at(c) < 0 && ground_item_at(c) < 0)
        {
            L.terrain[c] = T_DOOR;
        }
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// Public game API
// ---------------------------------------------------------------------------

void compute_fov()
{
    bn::memory::clear(N, world.visible[0]);
    int ox = cx(g.hero.pos), oy = cy(g.hero.pos);
    world.visible[g.hero.pos] = 1;
    lvl().set_seen(g.hero.pos);
    static const int mult[4][8] = {
        { 1, 0, 0, -1, -1, 0, 0, 1 },
        { 0, 1, -1, 0, 0, -1, 1, 0 },
        { 0, 1, 1, 0, 0, -1, -1, 0 },
        { 1, 0, 0, 1, -1, 0, 0, -1 },
    };

    for(int oct = 0; oct < 8; ++oct)
    {
        cast_light(ox, oy, 1, Frac(1, 1), Frac(0, 1), mult[0][oct], mult[1][oct], mult[2][oct], mult[3][oct]);
    }
}

void new_game(int cls, uint32_t seed)
{
    bn::memory::clear(sizeof(Game), *reinterpret_cast<uint8_t*>(&g));

    for(Level& L : levels)
    {
        L.generated = 0;
    }

    g.seed = seed;
    g.rng_state = seed ? seed : 0x1234567u;

    for(int i = 0; i < 8; ++i)
    {
        rnd_u32();
    }

    auto shuffle = [](uint8_t* a, int n) {
        for(int i = 0; i < n; ++i)
        {
            a[i] = uint8_t(i);
        }

        for(int i = n - 1; i > 0; --i)
        {
            int j = rnd(i + 1);
            uint8_t t = a[i]; a[i] = a[j]; a[j] = t;
        }
    };

    shuffle(g.potion_look, PO_COUNT);
    shuffle(g.scroll_look, SC_COUNT);
    shuffle(g.wand_look, WA_COUNT);
    shuffle(g.ring_look, RI_COUNT);

    Hero& h = g.hero;
    h.cls = uint8_t(cls);
    h.level = 1;
    h.str = cls == HC_KNIGHT ? 11 : 10;
    h.max_hp = h.hp = int16_t(cls == HC_KNIGHT ? 26 : cls == HC_MAGE ? 18 : 22);
    h.quick = 0xFF;

    auto weapon = [](int sub) {
        Item it;
        it.kind = IK_WEAPON;
        it.sub = uint8_t(sub);
        it.qty = 1;
        it.flags = IF_KNOWN;
        return it;
    };

    auto armor = [](int sub) {
        Item it;
        it.kind = IK_ARMOR;
        it.sub = uint8_t(sub);
        it.qty = 1;
        it.flags = IF_KNOWN;
        return it;
    };

    Item ration;
    ration.kind = IK_FOOD;
    ration.sub = FO_RATION;
    ration.qty = 1;

    switch(cls)
    {
    case HC_KNIGHT:
        h.weapon = weapon(WP_SWORD);
        h.armor = armor(AR_LEATHER);
        break;
    case HC_MAGE:
    {
        h.weapon = weapon(WP_STAFF);
        h.armor = armor(AR_ROBE);
        Item wand;
        wand.kind = IK_WAND;
        wand.sub = WA_SPARKS;
        wand.lvl = 1;
        wand.max_charges = wand.charges = 3;
        wand.qty = 1;
        wand.flags = IF_KNOWN;
        g.wand_known |= 1 << WA_SPARKS;
        add_to_bag(wand);
        h.quick = 0;
        break;
    }
    case HC_ROGUE:
    {
        h.weapon = weapon(WP_DAGGER);
        h.armor = armor(AR_ROBE);
        Item knives;
        knives.kind = IK_THROWN;
        knives.sub = TH_KNIFE;
        knives.qty = 6;
        knives.flags = IF_KNOWN;
        add_to_bag(knives);
        h.quick = 0;
        g.scroll_known |= 1 << SC_MAPPING;
        break;
    }
    case HC_RANGER:
    default:
    {
        h.weapon = weapon(WP_DAGGER);
        h.armor = armor(AR_ROBE);
        Item darts;
        darts.kind = IK_THROWN;
        darts.sub = TH_DART;
        darts.qty = 15;
        darts.flags = IF_KNOWN;
        add_to_bag(darts);
        h.quick = 0;
        g.potion_known |= 1 << PO_HEALING;
        break;
    }
    }

    add_to_bag(ration);
    g.depth = 1;
    g.max_depth = 1;
}

void enter_level(int depth, bool descending)
{
    bool first = ! levels[depth].generated;

    if(first)
    {
        generate_level(depth);
    }

    g.depth = uint8_t(depth);

    if(depth > g.max_depth)
    {
        g.max_depth = uint8_t(depth);
    }

    Level& L = lvl();
    g.hero.pos = descending ? L.entrance : L.exit;

    int mi = monster_at(g.hero.pos);

    if(mi >= 0)
    {
        int c = free_adjacent(g.hero.pos);

        if(c >= 0)
        {
            L.mons[mi].pos = uint16_t(c);
        }
        else
        {
            L.mons[mi].type = M_NONE;
        }
    }

    bn::memory::clear(N, world.fire[0]);
    bn::memory::clear(N, world.gas_toxic[0]);
    bn::memory::clear(N, world.gas_para[0]);
    world.tick_acc = 0;
    g.hero.burning = 0;

    compute_fov();
    build_hero_distance_map();

    render::set_zone(zone_of(depth));
    render::refresh_map();
    render::refresh_entities();
    render::snap_camera();
    render::refresh_hud();

    if(first)
    {
        static const char* const zone_msgs[4] = {
            "The damp Cellars stretch out before you.",
            "Old mine shafts creak in the dark.",
            "The air of the Crypt is cold and still.",
            "Heat rises from the Magma Halls.",
        };

        if((depth - 1) % 5 == 0)
        {
            msg(zone_msgs[zone_of(depth)], TC_CYAN);
        }

        if(is_boss_depth(depth))
        {
            msg("You sense a powerful presence...", TC_RED);
        }
    }

    bn::string<64> s("Depth ");
    s.append(bn::to_string<4>(depth));
    msg(s, TC_GREY);
}

void resume_level()
{
    bn::memory::clear(N, world.fire[0]);
    bn::memory::clear(N, world.gas_toxic[0]);
    bn::memory::clear(N, world.gas_para[0]);
    world.tick_acc = 0;
    compute_fov();
    build_hero_distance_map();
    render::set_zone(zone_of(g.depth));
    render::refresh_map();
    render::refresh_entities();
    render::snap_camera();
    render::refresh_hud();
    msg("Welcome back.", TC_GREY);
}

void hero_moved_into(int pos)
{
    Level& L = lvl();
    Hero& h = g.hero;
    int t = L.terrain[pos];

    if(t == T_TALL_GRASS)
    {
        L.terrain[pos] = T_GRASS;
    }

    if(t == T_TRAP_HIDDEN || t == T_TRAP)
    {
        if(t == T_TRAP_HIDDEN)
        {
            msg("A hidden trap!", TC_RED);
        }

        trigger_trap(pos);
    }

    if(t == T_LIQUID)
    {
        if(zone_of(g.depth) == 3)
        {
            if(! h.burning)
            {
                msg("The lava sears you!", TC_ORANGE);
            }

            h.burning = 4;
            damage_hero(rnd_range(3, 8), "lava");
        }
        else if(h.burning)
        {
            h.burning = 0;
            msg("The water puts out the flames.");
        }
    }

    // gold is collected automatically
    for(GroundItem& gi : L.items)
    {
        if(gi.item.kind == IK_GOLD && gi.pos == pos)
        {
            bn::string<64> s("You pick up ");
            s.append(bn::to_string<8>(gi.item.qty));
            s.append(" gold.");
            msg(s, TC_YELLOW);
            add_to_bag(gi.item);
            gi.item = Item();
        }
    }

    int gi = ground_item_at(pos);

    if(gi >= 0)
    {
        bn::string<64> s("You see ");
        s.append(item_name(L.items[gi].item));
        s.append('.');
        msg(s, TC_GREY);
    }

    search_around(g.hero.cls == HC_ROGUE ? 30 : 12);
}

bool hero_try_move(int dx, int dy, bool confirm_trap)
{
    Hero& h = g.hero;
    Level& L = lvl();

    if(dx)
    {
        h.facing_left = dx < 0;
    }

    int nx = cx(h.pos) + dx, ny = cy(h.pos) + dy;

    if(! inside(nx, ny))
    {
        return false;
    }

    int nc = cell(nx, ny);
    int mi = monster_at(nc);

    if(mi >= 0)
    {
        if(! can_step(h.pos, nc))
        {
            return false;
        }

        hero_attack(mi);
        end_hero_turn(h.haste ? 5 : 10);
        return true;
    }

    int t = L.terrain[nc];

    if(t == T_LOCKED_DOOR)
    {
        for(int i = 0; i < BAG_SIZE; ++i)
        {
            Item& it = h.bag[i];

            if(it.kind == IK_KEY && it.sub == g.depth)
            {
                consume_one(i);
                L.terrain[nc] = T_DOOR;
                msg("You unlock the vault door.", TC_YELLOW);
                end_hero_turn(10);
                return true;
            }
        }

        msg("The door is locked. Find its key.", TC_GREY);
        return false;
    }

    if(! passable_for_hero(nc) || ! can_step(h.pos, nc))
    {
        return false;
    }

    if(t == T_TRAP && ! confirm_trap)
    {
        msg("Step onto the trap? Move again to confirm.", TC_RED);
        return false;
    }

    if(t == T_LIQUID && zone_of(g.depth) == 3 && ! confirm_trap)
    {
        msg("That is lava! Move again to confirm.", TC_RED);
        return false;
    }

    if(t == T_DOOR)
    {
        L.terrain[nc] = T_DOOR_OPEN;
    }

    h.pos = uint16_t(nc);
    hero_moved_into(nc);
    end_hero_turn(h.haste ? 5 : 10);
    return true;
}

void hero_wait(bool search)
{
    if(search)
    {
        search_around(g.hero.cls == HC_ROGUE ? 100 : 70);
    }

    end_hero_turn(10);
}

bool hero_interact()
{
    Hero& h = g.hero;
    Level& L = lvl();
    int gi = ground_item_at(h.pos);

    if(gi >= 0)
    {
        Item& it = L.items[gi].item;

        if(it.kind == IK_HEART)
        {
            g.won = 1;
            msg("You hold the Ember Heart. Victory!", TC_ORANGE);
            it = Item();
            return true;
        }

        if(it.kind == IK_WAND && h.cls == HC_MAGE)
        {
            g.wand_known |= uint8_t(1 << it.sub);
        }

        if(add_to_bag(it))
        {
            bn::string<64> s("You take ");
            s.append(item_name(it));
            s.append('.');
            msg(s);
            it = Item();
            end_hero_turn(10);
        }
        else
        {
            msg("Your pack is full.", TC_RED);
        }

        return true;
    }

    int t = L.terrain[h.pos];

    if(t == T_STAIRS_DOWN)
    {
        if(g.depth < MAX_DEPTH)
        {
            enter_level(g.depth + 1, true);
        }

        return true;
    }

    if(t == T_STAIRS_UP)
    {
        if(g.depth > 1)
        {
            enter_level(g.depth - 1, false);
        }
        else
        {
            msg("You cannot leave without the Ember Heart.", TC_GREY);
        }

        return true;
    }

    return false;
}

namespace
{

void identify_potion(int sub)
{
    g.potion_known |= uint8_t(1 << sub);
}

void identify_scroll(int sub)
{
    g.scroll_known |= uint8_t(1 << sub);
}

void quaff(int sub)
{
    Hero& h = g.hero;
    bool was_known = g.potion_known & (1 << sub);
    identify_potion(sub);

    switch(sub)
    {
    case PO_HEALING:
        h.hp = h.max_hp;
        h.poison = 0;
        h.burning = 0;
        msg("Your wounds close. You feel much better.", TC_GREEN);
        render::float_text(h.pos, "healed", TC_GREEN);
        break;
    case PO_STRENGTH:
        ++h.str;
        msg("You feel stronger!", TC_YELLOW);
        render::float_text(h.pos, "+1 STR", TC_YELLOW);
        break;
    case PO_FIRE:
        msg(was_known ? "You set yourself alight!" : "The potion bursts into flames!", TC_ORANGE);

        for(int dy = -1; dy <= 1; ++dy)
        {
            for(int dx = -1; dx <= 1; ++dx)
            {
                int x = cx(h.pos) + dx, y = cy(h.pos) + dy;

                if(inside(x, y))
                {
                    ignite(cell(x, y));
                }
            }
        }

        h.burning = 4;
        break;
    case PO_TOXIC:
        msg("Foul gas billows from the flask!", TC_GREEN);
        release_gas(world.gas_toxic, h.pos, 90);
        break;
    case PO_MINDSIGHT:
        h.mindsight = 40;
        msg("You sense the minds around you.", TC_CYAN);
        break;
    case PO_HASTE:
        h.haste = 25;
        msg("You feel quick!", TC_CYAN);
        break;
    case PO_EXPERIENCE:
        msg("Knowledge floods your mind!", TC_YELLOW);
        gain_xp(xp_needed(h.level) - h.xp);
        break;
    case PO_INVISIBILITY:
        h.invisible = 30;
        msg("You fade into the shadows.", TC_CYAN);

        for(Monster& m : lvl().mons)
        {
            if(m.alive() && m.state == MS_HUNT)
            {
                m.state = MS_WANDER;
            }
        }
        break;
    default:
        break;
    }
}

void read_scroll(int sub)
{
    Hero& h = g.hero;
    identify_scroll(sub);

    switch(sub)
    {
    case SC_UPGRADE:
    case SC_IDENTIFY:
        // these need an item; with nothing to pick, the magic fizzles
        msg("The scroll's magic fades unused.", TC_GREY);
        break;
    case SC_TELEPORT:
        teleport_hero();
        break;
    case SC_MAPPING:
        for(int c = 0; c < N; ++c)
        {
            int t = lvl().terrain[c];

            if(t == T_SECRET_DOOR)
            {
                lvl().terrain[c] = T_DOOR;
            }

            if(t != T_WALL || true)
            {
                // reveal everything bordering open space
                bool near_open = false;

                for(int dy = -1; dy <= 1 && ! near_open; ++dy)
                {
                    for(int dx = -1; dx <= 1; ++dx)
                    {
                        int x = cx(c) + dx, y = cy(c) + dy;

                        if(inside(x, y) && ! (terrain_flags[lvl().terrain[cell(x, y)]] & TF_SOLID))
                        {
                            near_open = true;
                            break;
                        }
                    }
                }

                if(near_open)
                {
                    lvl().set_seen(c);
                }
            }
        }

        msg("A map of the level forms in your mind.", TC_CYAN);
        break;
    case SC_PURITY:
    {
        Item* slots[3] = { &h.weapon, &h.armor, &h.ring };
        bool any = false;

        for(Item* it : slots)
        {
            if(it->flags & IF_CURSED)
            {
                it->flags &= ~IF_CURSED;
                any = true;
            }
        }

        for(Item& it : h.bag)
        {
            if(it.flags & IF_CURSED)
            {
                it.flags &= ~IF_CURSED;
                any = true;
            }
        }

        msg(any ? "A malevolent aura lifts from your gear." : "You feel cleansed.", TC_CYAN);
        break;
    }
    case SC_FEAR:
        for(Monster& m : lvl().mons)
        {
            if(m.alive() && world.visible[m.pos] && ! (m.info().flags & MF_BOSS))
            {
                m.state = MS_FLEE;
                m.fear = 12;
            }
        }

        msg("A terrible wail echoes around you!", TC_RED);
        break;
    case SC_SLUMBER:
        for(Monster& m : lvl().mons)
        {
            if(m.alive() && world.visible[m.pos] && ! (m.info().flags & MF_BOSS))
            {
                m.state = MS_SLEEP;
            }
        }

        msg("A soothing hum fills the air.", TC_CYAN);
        break;
    case SC_RECHARGE:
        for(Item& it : h.bag)
        {
            if(it.kind == IK_WAND)
            {
                it.charges = it.max_charges;
            }
        }

        msg("Energy courses through your wands.", TC_CYAN);
        break;
    default:
        break;
    }
}

}

void hero_use_item(int bag_index)
{
    Hero& h = g.hero;
    Item it = h.bag[bag_index];

    switch(it.kind)
    {
    case IK_POTION:
        consume_one(bag_index);
        quaff(it.sub);
        end_hero_turn(10);
        break;
    case IK_SCROLL:
        consume_one(bag_index);
        read_scroll(it.sub);
        end_hero_turn(10);
        break;
    case IK_FOOD:
        consume_one(bag_index);

        if(it.sub == FO_RATION)
        {
            h.hunger = int16_t(imax(0, h.hunger - 600));
            msg("That hit the spot.", TC_GREEN);
        }
        else
        {
            h.hunger = int16_t(imax(0, h.hunger - 200));

            if(chance(30))
            {
                h.poison = 5;
                msg("That meat was off...", TC_GREEN);
            }
            else
            {
                msg("Chewy, but filling.");
            }
        }

        end_hero_turn(20);
        break;
    default:
        break;
    }
}

void hero_apply_scroll_target(int scroll_index, int item_ref)
{
    Hero& h = g.hero;
    Item scroll = h.bag[scroll_index];
    Item* target = nullptr;

    if(item_ref >= 0 && item_ref < BAG_SIZE)
    {
        target = &h.bag[item_ref];
    }
    else if(item_ref == 100)
    {
        target = &h.weapon;
    }
    else if(item_ref == 101)
    {
        target = &h.armor;
    }
    else if(item_ref == 102)
    {
        target = &h.ring;
    }

    consume_one(scroll_index);
    identify_scroll(scroll.sub);

    if(! target || target->empty())
    {
        msg("The scroll's magic fades unused.", TC_GREY);
        end_hero_turn(10);
        return;
    }

    if(scroll.sub == SC_UPGRADE)
    {
        target->lvl = int8_t(target->lvl + 1);
        target->flags &= ~IF_CURSED;

        if(target->kind == IK_WAND)
        {
            ++target->max_charges;
            ++target->charges;
        }

        bn::string<64> s("Your ");
        s.append(item_name(*target));
        s.append(" glows.");
        msg(s, TC_YELLOW);
    }
    else
    {
        target->flags |= IF_KNOWN;

        switch(target->kind)
        {
        case IK_POTION: identify_potion(target->sub); break;
        case IK_SCROLL: identify_scroll(target->sub); break;
        case IK_WAND: g.wand_known |= uint8_t(1 << target->sub); break;
        case IK_RING: g.ring_known |= uint8_t(1 << target->sub); break;
        default: break;
        }

        bn::string<64> s("It is ");
        s.append(item_name(*target));
        s.append('.');
        msg(s, TC_CYAN);
    }

    end_hero_turn(10);
}

void hero_throw_item(int bag_index, int target)
{
    Hero& h = g.hero;
    Item it = h.bag[bag_index];
    it.qty = 1;
    consume_one(bag_index);

    uint16_t path[32];
    int n = trace(h.pos, target, path, 32, true);
    int land = n > 0 ? path[n - 1] : h.pos;
    int fx = it.kind == IK_THROWN ? (it.sub == TH_DART ? gfx::FX_BOLT4 : gfx::FX_BOLT0) : gfx::FX_BOLT3;
    render::projectile(h.pos, land, fx);
    int mi = monster_at(land);

    if(it.kind == IK_POTION)
    {
        identify_potion(it.sub);

        if(it.sub == PO_FIRE)
        {
            msg("The flask shatters in a burst of flame!", TC_ORANGE);

            for(int dy = -1; dy <= 1; ++dy)
            {
                for(int dx = -1; dx <= 1; ++dx)
                {
                    int x = cx(land) + dx, y = cy(land) + dy;

                    if(inside(x, y))
                    {
                        ignite(cell(x, y));
                    }
                }
            }
        }
        else if(it.sub == PO_TOXIC)
        {
            msg("The flask shatters, releasing foul gas!", TC_GREEN);
            release_gas(world.gas_toxic, land, 90);
        }
        else
        {
            g.potion_known &= uint8_t(~(1 << it.sub));  // nothing learned from a splash
            msg("The flask shatters harmlessly.", TC_GREY);
        }

        end_hero_turn(10);
        return;
    }

    if(mi >= 0)
    {
        Monster& m = lvl().mons[mi];
        int acc = hero_accuracy() + (h.cls == HC_RANGER ? 8 : 0);

        if(it.kind == IK_THROWN && (m.state == MS_SLEEP || hit_roll(acc, m.info().eva)))
        {
            int dmg = it.sub == TH_DART ? rnd_range(2, 5) : rnd_range(3, 8);

            if(h.cls == HC_RANGER)
            {
                dmg += 1 + h.level / 3;
            }

            dmg -= rnd(m.info().dr + 1);
            render::flash_cell(land, gfx::FX_HIT, 5);
            damage_monster(mi, imax(1, dmg), true);
        }
        else if(it.kind == IK_THROWN)
        {
            render::float_text(land, "miss", TC_GREY);
        }
        else
        {
            damage_monster(mi, 1, true);
        }
    }

    bool breaks = it.kind == IK_THROWN && mi >= 0 && chance(h.cls == HC_RANGER ? 10 : 30);

    if(! breaks)
    {
        if(lvl().terrain[land] == T_LIQUID && it.kind != IK_THROWN)
        {
            msg("It sinks out of sight.", TC_GREY);
        }
        else
        {
            drop_near(land, it);
        }
    }

    end_hero_turn(10);
}

void hero_zap_wand(int bag_index, int target)
{
    Hero& h = g.hero;
    Item& wand = h.bag[bag_index];

    if(wand.charges == 0)
    {
        msg("The wand fizzles.", TC_GREY);
        wand.flags |= IF_KNOWN;
        end_hero_turn(10);
        return;
    }

    --wand.charges;
    bool was_known = item_known(wand);
    g.wand_known |= uint8_t(1 << wand.sub);

    if(! was_known)
    {
        bn::string<64> s("It is a ");
        s.append(item_name(wand));
        s.append('!');
        msg(s, TC_CYAN);
    }

    uint16_t path[32];
    int n = trace(h.pos, target, path, 32, wand.sub == WA_BLINK);
    int land = n > 0 ? path[n - 1] : h.pos;
    static const int bolt[WA_COUNT] = { gfx::FX_BOLT0, gfx::FX_BOLT1, gfx::FX_BOLT2, gfx::FX_BOLT3, gfx::FX_BOLT4 };
    render::projectile(h.pos, land, bolt[wand.sub]);
    int mi = monster_at(land);
    int lv = wand.lvl;

    switch(wand.sub)
    {
    case WA_SPARKS:
        if(mi >= 0)
        {
            damage_monster(mi, rnd_range(3 + lv, 7 + lv * 3), true);
        }
        break;
    case WA_FROST:
        if(mi >= 0)
        {
            Monster& m = lvl().mons[mi];
            int frost = (m.info().flags & MF_BOSS) ? 2 : 3 + lv;
            damage_monster(mi, rnd_range(2, 5 + lv), true);

            if(m.alive())
            {
                m.frozen = uint8_t(frost);
                msg("It is frozen solid!", TC_CYAN);
            }
        }
        break;
    case WA_BLINK:
    {
        int dest = land;

        if(mi >= 0 && n >= 2)
        {
            dest = path[n - 2];
        }
        else if(mi >= 0)
        {
            dest = h.pos;
        }

        if(dest != h.pos && ! solid(dest))
        {
            h.pos = uint16_t(dest);
            msg("You blink across the room.", TC_CYAN);
            hero_moved_into(dest);
        }
        break;
    }
    case WA_FIRE:
        if(mi >= 0)
        {
            damage_monster(mi, rnd_range(2 + lv, 6 + lv * 2), true);
        }

        ignite(land);
        break;
    case WA_VENOM:
        if(mi >= 0)
        {
            Monster& m = lvl().mons[mi];
            m.poison = uint8_t(imin(60, m.poison + 5 + lv * 3));
            damage_monster(mi, 1, true);
        }
        break;
    default:
        break;
    }

    end_hero_turn(10);
}

void hero_drop_item(int bag_index)
{
    Item it = g.hero.bag[bag_index];
    g.hero.bag[bag_index] = Item();

    if(g.hero.quick == bag_index)
    {
        g.hero.quick = 0xFF;
    }

    drop_near(g.hero.pos, it);
    bn::string<64> s("You drop ");
    s.append(item_name(it));
    s.append('.');
    msg(s);
    end_hero_turn(10);
}

void hero_equip(int bag_index)
{
    Hero& h = g.hero;
    Item& it = h.bag[bag_index];
    Item* slot = it.kind == IK_WEAPON ? &h.weapon : it.kind == IK_ARMOR ? &h.armor : it.kind == IK_RING ? &h.ring
                                                                                                          : nullptr;

    if(! slot)
    {
        return;
    }

    if(! slot->empty() && (slot->flags & IF_CURSED))
    {
        bn::string<64> s("Your ");
        s.append(item_name(*slot));
        s.append(" is cursed!");
        msg(s, TC_RED);
        slot->flags |= IF_KNOWN;
        return;
    }

    Item old = *slot;
    *slot = it;
    it = old;

    if(h.quick == bag_index)
    {
        h.quick = 0xFF;
    }

    bn::string<64> s("You equip ");
    s.append(item_name(*slot));
    s.append('.');
    msg(s);

    if(slot->flags & IF_CURSED)
    {
        slot->flags |= IF_KNOWN;
        msg("It binds to you painfully. Cursed!", TC_RED);
    }

    if(slot->kind == IK_RING && item_known(*slot) == false && slot->sub != RI_SHADOWS)
    {
        g.ring_known |= uint8_t(1 << slot->sub);
    }

    end_hero_turn(slot->kind == IK_ARMOR ? 20 : 10);
}

void hero_unequip(int which)
{
    Hero& h = g.hero;
    Item* slot = which == 0 ? &h.weapon : which == 1 ? &h.armor : &h.ring;

    if(slot->empty())
    {
        return;
    }

    if(slot->flags & IF_CURSED)
    {
        slot->flags |= IF_KNOWN;
        msg("You can't remove it. It is cursed!", TC_RED);
        return;
    }

    if(! add_to_bag(*slot))
    {
        msg("Your pack is full.", TC_RED);
        return;
    }

    *slot = Item();
    end_hero_turn(10);
}

void end_hero_turn(int time_cost)
{
    Hero& h = g.hero;
    ++g.turns;

    compute_fov();
    build_hero_distance_map();

    // Monsters accumulate energy proportional to the time the hero spent.
    for(int i = 0; i < MAX_MONS && ! g.dead && ! g.won; ++i)
    {
        Monster& m = lvl().mons[i];

        if(! m.alive())
        {
            continue;
        }

        m.energy = int16_t(m.energy + time_cost * m.info().speed);

        while(m.alive() && m.energy >= 100 && ! g.dead)
        {
            m.energy = int16_t(m.energy - 100);
            monster_act(i);
        }
    }

    world.tick_acc = uint16_t(world.tick_acc + time_cost);

    while(world.tick_acc >= 10 && ! g.dead)
    {
        world.tick_acc = uint16_t(world.tick_acc - 10);
        world_tick();
    }

    if(h.paralysed)
    {
        --h.paralysed;
    }

    close_doors();
    compute_fov();
    build_hero_distance_map();
    render::refresh_map();
    render::refresh_entities();
    render::refresh_hud();
}

}

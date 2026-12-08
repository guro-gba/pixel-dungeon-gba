// Emberdeep - procedural level generation.

#include "emb.h"
#include "bn_memory.h"

namespace emb
{

namespace
{

struct Room
{
    int x0, y0, x1, y1;   // interior, inclusive
    int doors;
    bool special;

    [[nodiscard]] int w() const { return x1 - x0 + 1; }
    [[nodiscard]] int h() const { return y1 - y0 + 1; }
    [[nodiscard]] int ccx() const { return (x0 + x1) / 2; }
    [[nodiscard]] int ccy() const { return (y0 + y1) / 2; }
    [[nodiscard]] bool contains(int x, int y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
    [[nodiscard]] bool on_perimeter(int x, int y) const
    {
        return x >= x0 - 1 && x <= x1 + 1 && y >= y0 - 1 && y <= y1 + 1 && ! contains(x, y);
    }
};

constexpr int MAX_ROOMS = 14;

Room rooms[MAX_ROOMS];
int room_count;
uint8_t room_id[N];        // 0 = none, room index + 1 for interior + perimeter
uint8_t adjacency[MAX_ROOMS][MAX_ROOMS];

uint16_t bfs_queue[N];
int16_t bfs_prev[N];

Level* L;

void set_t(int x, int y, int t)
{
    L->terrain[cell(x, y)] = uint8_t(t);
}

int get_t(int x, int y)
{
    return L->terrain[cell(x, y)];
}

bool rect_free(int x0, int y0, int x1, int y1)
{
    // the room plus its wall plus one cell of corridor space
    for(int y = y0 - 2; y <= y1 + 2; ++y)
    {
        for(int x = x0 - 2; x <= x1 + 2; ++x)
        {
            if(! inside(x, y))
            {
                return false;
            }

            if(room_id[cell(x, y)])
            {
                return false;
            }
        }
    }

    return x0 >= 2 && y0 >= 2 && x1 <= W - 3 && y1 <= H - 3;
}

void add_room(int x0, int y0, int x1, int y1)
{
    Room& r = rooms[room_count];
    r = { x0, y0, x1, y1, 0, false };
    ++room_count;

    for(int y = y0 - 1; y <= y1 + 1; ++y)
    {
        for(int x = x0 - 1; x <= x1 + 1; ++x)
        {
            room_id[cell(x, y)] = uint8_t(room_count);
        }
    }

    for(int y = y0; y <= y1; ++y)
    {
        for(int x = x0; x <= x1; ++x)
        {
            set_t(x, y, T_FLOOR);
        }
    }
}

// Pick a door cell on room a's wall that faces point (tx, ty).
int pick_door(const Room& r, int tx, int ty)
{
    int dx = tx - r.ccx();
    int dy = ty - r.ccy();
    int side;  // 0 left 1 right 2 top 3 bottom

    if(abs(dx) * r.h() > abs(dy) * r.w())
    {
        side = dx < 0 ? 0 : 1;
    }
    else
    {
        side = dy < 0 ? 2 : 3;
    }

    // Reuse an existing door on that side sometimes.
    for(int attempt = 0; attempt < 2; ++attempt)
    {
        int x, y;

        if(side <= 1)
        {
            x = side == 0 ? r.x0 - 1 : r.x1 + 1;
            y = rnd_range(r.y0, r.y1);
        }
        else
        {
            y = side == 2 ? r.y0 - 1 : r.y1 + 1;
            x = rnd_range(r.x0, r.x1);
        }

        int ox = x + (side == 0 ? -1 : side == 1 ? 1 : 0);
        int oy = y + (side == 2 ? -1 : side == 3 ? 1 : 0);

        if(ox >= 1 && oy >= 1 && ox <= W - 2 && oy <= H - 2)
        {
            return cell(x, y);
        }

        side ^= 1;
    }

    return -1;
}

int outward(const Room& r, int door)
{
    int x = cx(door), y = cy(door);

    if(x == r.x0 - 1) return cell(x - 1, y);
    if(x == r.x1 + 1) return cell(x + 1, y);
    if(y == r.y0 - 1) return cell(x, y - 1);
    return cell(x, y + 1);
}

// Route a corridor between two outside-door cells avoiding room footprints.
bool route(int from, int to)
{
    for(int i = 0; i < N; ++i)
    {
        bfs_prev[i] = -1;
    }

    int head = 0, tail = 0;
    bfs_queue[tail++] = uint16_t(from);
    bfs_prev[from] = int16_t(from);
    static const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
    int order[4] = { 0, 1, 2, 3 };

    // Shuffle neighbour order once per corridor for variety.
    for(int i = 3; i > 0; --i)
    {
        int j = rnd(i + 1);
        int t = order[i]; order[i] = order[j]; order[j] = t;
    }

    while(head < tail)
    {
        int c = bfs_queue[head++];

        if(c == to)
        {
            break;
        }

        int x = cx(c), y = cy(c);

        for(int k = 0; k < 4; ++k)
        {
            int nx = x + dirs[order[k]][0], ny = y + dirs[order[k]][1];

            if(nx < 1 || ny < 1 || nx > W - 2 || ny > H - 2)
            {
                continue;
            }

            int nc = cell(nx, ny);

            if(bfs_prev[nc] >= 0 || (room_id[nc] && nc != to))
            {
                continue;
            }

            bfs_prev[nc] = int16_t(c);
            bfs_queue[tail++] = uint16_t(nc);
        }
    }

    if(bfs_prev[to] < 0)
    {
        return false;
    }

    int c = to;

    while(true)
    {
        L->terrain[c] = T_FLOOR;

        if(c == from)
        {
            break;
        }

        c = bfs_prev[c];
    }

    return true;
}

bool connect(int a, int b)
{
    Room& ra = rooms[a];
    Room& rb = rooms[b];

    for(int attempt = 0; attempt < 6; ++attempt)
    {
        int da = pick_door(ra, rb.ccx(), rb.ccy());
        int db = pick_door(rb, ra.ccx(), ra.ccy());

        if(da < 0 || db < 0)
        {
            continue;
        }

        int oa = outward(ra, da), ob = outward(rb, db);

        if(room_id[oa] || room_id[ob])
        {
            continue;
        }

        if(route(oa, ob))
        {
            L->terrain[da] = T_DOOR;
            L->terrain[db] = T_DOOR;
            ++ra.doors;
            ++rb.doors;
            adjacency[a][b] = adjacency[b][a] = 1;
            return true;
        }
    }

    return false;
}

bool all_connected()
{
    uint8_t reached[MAX_ROOMS] = {};
    int stack[MAX_ROOMS];
    int sp = 0;
    stack[sp++] = 0;
    reached[0] = 1;

    while(sp)
    {
        int r = stack[--sp];

        for(int o = 0; o < room_count; ++o)
        {
            if(adjacency[r][o] && ! reached[o])
            {
                reached[o] = 1;
                stack[sp++] = o;
            }
        }
    }

    for(int r = 0; r < room_count; ++r)
    {
        if(! reached[r])
        {
            return false;
        }
    }

    return true;
}

int random_interior(const Room& r)
{
    return cell(rnd_range(r.x0, r.x1), rnd_range(r.y0, r.y1));
}

bool free_floor(int c)
{
    int t = L->terrain[c];
    return t == T_FLOOR || t == T_GRASS || t == T_EMBERS;
}

bool near_door(int c)
{
    int x = cx(c), y = cy(c);

    for(int dy = -1; dy <= 1; ++dy)
    {
        for(int dx = -1; dx <= 1; ++dx)
        {
            int t = get_t(x + dx, y + dy);

            if(t == T_DOOR || t == T_LOCKED_DOOR || t == T_SECRET_DOOR || t == T_DOOR_OPEN)
            {
                return true;
            }
        }
    }

    return false;
}

int item_count_at(int c)
{
    int n = 0;

    for(const GroundItem& gi : L->items)
    {
        if(gi.item.kind != IK_NONE && gi.pos == c)
        {
            ++n;
        }
    }

    return n;
}

void drop_item(int c, const Item& item)
{
    for(GroundItem& gi : L->items)
    {
        if(gi.item.kind == IK_NONE)
        {
            gi.pos = uint16_t(c);
            gi.item = item;
            return;
        }
    }
}

int random_free_cell_in(const Room& r)
{
    for(int i = 0; i < 40; ++i)
    {
        int c = random_interior(r);

        if(free_floor(c) && ! item_count_at(c) && c != L->entrance && c != L->exit)
        {
            return c;
        }
    }

    return -1;
}

void patch(const Room& r, int t, int percent)
{
    // Cellular blob inside a room.
    uint8_t tmp[16 * 16] = {};
    int w = r.w(), h = r.h();

    for(int i = 0; i < w * h; ++i)
    {
        tmp[i] = chance(percent) ? 1 : 0;
    }

    for(int pass = 0; pass < 2; ++pass)
    {
        uint8_t out[16 * 16];

        for(int y = 0; y < h; ++y)
        {
            for(int x = 0; x < w; ++x)
            {
                int n = 0;

                for(int dy = -1; dy <= 1; ++dy)
                {
                    for(int dx = -1; dx <= 1; ++dx)
                    {
                        int xx = x + dx, yy = y + dy;

                        if(xx >= 0 && yy >= 0 && xx < w && yy < h)
                        {
                            n += tmp[yy * w + xx];
                        }
                    }
                }

                out[y * w + x] = n >= 5 ? 1 : 0;
            }
        }

        bn::memory::copy(out[0], w * h, tmp[0]);
    }

    for(int y = 0; y < h; ++y)
    {
        for(int x = 0; x < w; ++x)
        {
            if(tmp[y * w + x] && get_t(r.x0 + x, r.y0 + y) == T_FLOOR)
            {
                set_t(r.x0 + x, r.y0 + y, t);
            }
        }
    }
}

void decorate_room(const Room& r, int depth)
{
    int roll = rnd(100);

    if(roll < 22)
    {
        patch(r, T_GRASS, 55);

        if(chance(60))
        {
            patch(r, T_TALL_GRASS, 50);
        }
    }
    else if(roll < 38)
    {
        patch(r, T_LIQUID, depth > 15 ? 45 : 55);
    }
    else if(roll < 50 && r.w() >= 5 && r.h() >= 5)
    {
        // pillars / statues in the corners
        int pts[4][2] = { {r.x0 + 1, r.y0 + 1}, {r.x1 - 1, r.y0 + 1}, {r.x0 + 1, r.y1 - 1}, {r.x1 - 1, r.y1 - 1} };

        for(auto& p : pts)
        {
            if(! near_door(cell(p[0], p[1])))
            {
                set_t(p[0], p[1], T_STATUE);
            }
        }
    }
}

void make_library(Room& r)
{
    r.special = true;

    for(int x = r.x0; x <= r.x1; ++x)
    {
        int c = cell(x, r.y0);

        if(! near_door(c) && r.h() > 3)
        {
            L->terrain[c] = T_BOOKSHELF;
        }
    }

    for(int i = 0; i < 2; ++i)
    {
        int c = random_free_cell_in(r);

        if(c >= 0)
        {
            Item it;
            it.kind = IK_SCROLL;
            it.sub = uint8_t(rnd(100) < 30 ? SC_IDENTIFY : rnd(SC_COUNT));
            it.qty = 1;
            drop_item(c, it);
        }
    }
}

void make_vault(Room& r, int depth)
{
    r.special = true;

    // its single door becomes locked; the key lies elsewhere on the level
    for(int y = r.y0 - 1; y <= r.y1 + 1; ++y)
    {
        for(int x = r.x0 - 1; x <= r.x1 + 1; ++x)
        {
            if(r.on_perimeter(x, y) && (get_t(x, y) == T_DOOR || get_t(x, y) == T_FLOOR))
            {
                set_t(x, y, T_LOCKED_DOOR);
            }
        }
    }

    int c = cell(r.ccx(), r.ccy());
    set_t(cx(c), cy(c), T_PEDESTAL);
    Item it = random_item(depth + 2);

    if(it.kind == IK_GOLD || it.kind == IK_FOOD)
    {
        it.kind = IK_WAND;
        it.sub = uint8_t(rnd(WA_COUNT));
        it.lvl = 1;
        it.max_charges = it.charges = 3;
        it.qty = 1;
        it.flags = 0;
    }

    it.flags &= ~IF_CURSED;

    if(it.lvl < 1 && (it.kind == IK_WEAPON || it.kind == IK_ARMOR || it.kind == IK_RING))
    {
        it.lvl = uint8_t(rnd_range(1, 2));
    }

    drop_item(c, it);

    int extra = random_free_cell_in(r);

    if(extra >= 0)
    {
        Item gold;
        gold.kind = IK_GOLD;
        gold.qty = uint16_t(rnd_range(30, 60) + depth * 10);
        drop_item(extra, gold);
    }
}

void make_garden(Room& r)
{
    r.special = true;

    for(int y = r.y0; y <= r.y1; ++y)
    {
        for(int x = r.x0; x <= r.x1; ++x)
        {
            if(get_t(x, y) == T_FLOOR)
            {
                set_t(x, y, chance(70) ? T_TALL_GRASS : T_GRASS);
            }
        }
    }

    int c = random_interior(r);
    Item food;
    food.kind = IK_FOOD;
    food.sub = FO_RATION;
    food.qty = 1;
    drop_item(c, food);
}

void place_traps(int depth)
{
    int count = 1 + depth / 3;

    if(count > 7)
    {
        count = 7;
    }

    for(int i = 0; i < count; ++i)
    {
        for(int attempt = 0; attempt < 50; ++attempt)
        {
            int c = rnd(N);

            if(L->terrain[c] != T_FLOOR || near_door(c) || c == L->entrance || c == L->exit)
            {
                continue;
            }

            int dx = cx(c) - cx(L->entrance), dy = cy(c) - cy(L->entrance);

            if(dx * dx + dy * dy < 9)
            {
                continue;
            }

            int kind;
            int r = rnd(100);

            if(depth <= 2)
            {
                kind = r < 60 ? TRAP_SPIKE : r < 80 ? TRAP_TOXIC : TRAP_ALARM;
            }
            else
            {
                kind = 1 + rnd(TRAP_COUNT - 1);
            }

            L->terrain[c] = chance(85) ? T_TRAP_HIDDEN : T_TRAP;
            L->trap[c] = uint8_t(kind);
            break;
        }
    }
}

void place_monsters(int depth, int count, const Room* skip)
{
    int placed = 0;

    for(int attempt = 0; attempt < 200 && placed < count; ++attempt)
    {
        int c = rnd(N);
        int t = L->terrain[c];

        if(! (terrain_flags[t] & TF_PASS) || (terrain_flags[t] & TF_AVOID) || t == T_STAIRS_UP)
        {
            continue;
        }

        if(skip && skip->contains(cx(c), cy(c)))
        {
            continue;
        }

        bool taken = false;

        for(const Monster& m : L->mons)
        {
            if(m.alive() && m.pos == c)
            {
                taken = true;
            }
        }

        if(taken)
        {
            continue;
        }

        for(Monster& m : L->mons)
        {
            if(! m.alive())
            {
                m = make_monster(random_monster_type(depth), c, depth);
                m.state = chance(65) ? MS_SLEEP : MS_WANDER;
                m.target = uint16_t(c);
                ++placed;
                break;
            }
        }
    }
}

int bfs_distance_from(int start, int goal)
{
    for(int i = 0; i < N; ++i)
    {
        bfs_prev[i] = -1;
    }

    int head = 0, tail = 0;
    bfs_queue[tail++] = uint16_t(start);
    bfs_prev[start] = 0;

    while(head < tail)
    {
        int c = bfs_queue[head++];

        if(c == goal)
        {
            return bfs_prev[c];
        }

        int x = cx(c), y = cy(c);
        static const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

        for(auto& d : dirs)
        {
            int nx = x + d[0], ny = y + d[1];

            if(! inside(nx, ny))
            {
                continue;
            }

            int nc = cell(nx, ny);
            int t = L->terrain[nc];

            if(bfs_prev[nc] >= 0 || ! ((terrain_flags[t] & TF_PASS) || t == T_LOCKED_DOOR))
            {
                continue;
            }

            bfs_prev[nc] = int16_t(bfs_prev[c] + 1);
            bfs_queue[tail++] = uint16_t(nc);
        }
    }

    return -1;
}

bool build_layout(int depth)
{
    bn::memory::clear(N, L->terrain[0]);
    bn::memory::clear(N, L->trap[0]);

    for(int i = 0; i < N; ++i)
    {
        L->terrain[i] = T_WALL;
        room_id[i] = 0;
    }

    for(auto& row : adjacency)
    {
        for(auto& a : row)
        {
            a = 0;
        }
    }

    room_count = 0;
    bool boss = is_boss_depth(depth);

    if(boss)
    {
        // a large arena in the middle of the map
        add_room(9, 10, 22, 20);
    }

    int target = rnd_range(9, 12);

    for(int attempt = 0; attempt < 400 && room_count < target; ++attempt)
    {
        int w = rnd_range(3, 8);
        int h = rnd_range(3, 6);

        if(chance(20))
        {
            w = rnd_range(3, 4);
            h = rnd_range(3, 4);
        }

        int x0 = rnd_range(2, W - 3 - w);
        int y0 = rnd_range(2, H - 3 - h);

        if(rect_free(x0, y0, x0 + w - 1, y0 + h - 1))
        {
            add_room(x0, y0, x0 + w - 1, y0 + h - 1);
        }
    }

    if(room_count < 5)
    {
        return false;
    }

    // Minimum spanning tree over room centres (Prim).
    uint8_t in_tree[MAX_ROOMS] = {};
    in_tree[0] = 1;

    for(int added = 1; added < room_count; ++added)
    {
        int best_a = -1, best_b = -1, best_d = 1 << 30;

        for(int a = 0; a < room_count; ++a)
        {
            if(! in_tree[a])
            {
                continue;
            }

            for(int b = 0; b < room_count; ++b)
            {
                if(in_tree[b])
                {
                    continue;
                }

                int dx = rooms[a].ccx() - rooms[b].ccx(), dy = rooms[a].ccy() - rooms[b].ccy();
                int d = dx * dx + dy * dy;

                if(d < best_d)
                {
                    best_d = d;
                    best_a = a;
                    best_b = b;
                }
            }
        }

        in_tree[best_b] = 1;
        connect(best_a, best_b);
    }

    // A few extra loops.
    int extra = rnd_range(1, 3);

    for(int i = 0; i < extra * 4 && extra > 0; ++i)
    {
        int a = rnd(room_count), b = rnd(room_count);

        if(a == b || adjacency[a][b])
        {
            continue;
        }

        int dx = rooms[a].ccx() - rooms[b].ccx(), dy = rooms[a].ccy() - rooms[b].ccy();

        if(dx * dx + dy * dy < 200 && connect(a, b))
        {
            --extra;
        }
    }

    if(! all_connected())
    {
        return false;
    }

    // Some doors are just open archways.
    for(int i = 0; i < N; ++i)
    {
        if(L->terrain[i] == T_DOOR && chance(25))
        {
            L->terrain[i] = T_FLOOR;
        }
    }

    return true;
}

}

int zone_of(int depth)
{
    int z = (depth - 1) / 5;
    return z < 0 ? 0 : (z > 3 ? 3 : z);
}

bool is_boss_depth(int depth)
{
    return depth % 5 == 0;
}

int random_monster_type(int depth)
{
    // Each zone has three regulars; a few stragglers from the zone above.
    int z = zone_of(depth);
    int base = z * 3;

    if(depth > 1 && chance(15) && z > 0)
    {
        return (z - 1) * 3 + rnd(3);
    }

    int pos_in_zone = (depth - 1) % 5;
    int r = rnd(100);

    if(pos_in_zone == 0)
    {
        return base + (r < 70 ? 0 : 1);
    }

    if(pos_in_zone == 1)
    {
        return base + (r < 45 ? 0 : r < 85 ? 1 : 2);
    }

    return base + (r < 30 ? 0 : r < 65 ? 1 : 2);
}

Monster make_monster(int type, int pos, int depth)
{
    Monster m;
    m.type = uint8_t(type);
    const MonsterInfo& info = monster_info[type];
    m.hp = m.max_hp = int16_t(info.hp);
    m.pos = uint16_t(pos);
    m.target = uint16_t(pos);
    m.state = MS_SLEEP;
    (void) depth;
    return m;
}

Item random_item(int depth)
{
    Item it;
    it.qty = 1;
    int r = rnd(100);

    if(r < 28)
    {
        it.kind = IK_POTION;
        int p = rnd(100);
        it.sub = uint8_t(p < 30 ? PO_HEALING : p < 42 ? PO_FIRE : p < 54 ? PO_TOXIC : p < 66 ? PO_MINDSIGHT :
                         p < 77 ? PO_HASTE : p < 89 ? PO_INVISIBILITY : p < 95 ? PO_EXPERIENCE : PO_STRENGTH);
    }
    else if(r < 56)
    {
        it.kind = IK_SCROLL;
        int s = rnd(100);
        it.sub = uint8_t(s < 28 ? SC_IDENTIFY : s < 40 ? SC_TELEPORT : s < 52 ? SC_MAPPING : s < 64 ? SC_PURITY :
                         s < 74 ? SC_FEAR : s < 84 ? SC_SLUMBER : s < 94 ? SC_RECHARGE : SC_UPGRADE);
    }
    else if(r < 66)
    {
        it.kind = IK_WEAPON;
        int tier = depth / 4 + rnd(3) - 1;
        int idx = tier < 0 ? rnd(2) : tier >= 5 ? WP_GREATSWORD : tier + 2;

        if(idx >= WP_COUNT)
        {
            idx = WP_COUNT - 1;
        }

        it.sub = uint8_t(idx);
    }
    else if(r < 74)
    {
        it.kind = IK_ARMOR;
        int tier = depth / 5 + rnd(3) - 1;
        it.sub = uint8_t(tier < 1 ? 1 : tier > 3 ? 3 : tier);
    }
    else if(r < 79)
    {
        it.kind = IK_WAND;
        it.sub = uint8_t(rnd(WA_COUNT));
        it.lvl = int8_t(depth > 10 ? rnd_range(0, 2) : rnd_range(0, 1));
        it.max_charges = it.charges = uint8_t(2 + it.lvl);
    }
    else if(r < 82)
    {
        it.kind = IK_RING;
        it.sub = uint8_t(rnd(RI_COUNT));
        it.lvl = int8_t(1 + (depth > 8 ? rnd(2) : 0));
    }
    else if(r < 89)
    {
        it.kind = IK_FOOD;
        it.sub = chance(70) ? FO_RATION : FO_MEAT;
    }
    else
    {
        it.kind = IK_THROWN;
        it.sub = uint8_t(depth > 6 && chance(50) ? TH_KNIFE : TH_DART);
        it.qty = uint16_t(rnd_range(4, 9));
        it.flags = IF_KNOWN;
    }

    if(it.kind == IK_WEAPON || it.kind == IK_ARMOR || it.kind == IK_RING)
    {
        int roll = rnd(100);

        if(roll < 15)
        {
            it.flags |= IF_CURSED;
            it.lvl = int8_t(-rnd_range(1, 3));
        }
        else if(roll < 35 && it.kind != IK_RING)
        {
            it.lvl = int8_t(rnd_range(1, 1 + depth / 8));
        }
    }

    return it;
}

void generate_level(int depth)
{
    L = &levels[depth];

    while(true)
    {
        for(GroundItem& gi : L->items)
        {
            gi.item = Item();
        }

        for(Monster& m : L->mons)
        {
            m = Monster();
        }

        if(build_layout(depth))
        {
            break;
        }
    }

    bn::memory::clear(N / 8, L->seen[0]);
    bool boss = is_boss_depth(depth);

    // Entrance and exit rooms: the pair furthest apart.
    int entrance_room = 0, exit_room = 1;

    if(boss)
    {
        exit_room = 0;  // arena
        int best = -1;

        for(int r = 1; r < room_count; ++r)
        {
            int dx = rooms[r].ccx() - rooms[0].ccx(), dy = rooms[r].ccy() - rooms[0].ccy();
            int d = dx * dx + dy * dy;

            if(d > best)
            {
                best = d;
                entrance_room = r;
            }
        }
    }
    else
    {
        entrance_room = rnd(room_count);
        int best = -1;
        int sx = rooms[entrance_room].ccx(), sy = rooms[entrance_room].ccy();

        for(int r = 0; r < room_count; ++r)
        {
            if(r == entrance_room)
            {
                continue;
            }

            int d = bfs_distance_from(cell(sx, sy), cell(rooms[r].ccx(), rooms[r].ccy()));

            if(d > best)
            {
                best = d;
                exit_room = r;
            }
        }
    }

    Room& er = rooms[entrance_room];
    Room& xr = rooms[exit_room];
    er.special = true;
    xr.special = true;

    for(int attempt = 0; ; ++attempt)
    {
        int c = random_interior(er);

        if(! near_door(c) || attempt > 30)
        {
            L->entrance = uint16_t(c);
            break;
        }
    }

    L->terrain[L->entrance] = T_STAIRS_UP;

    if(boss)
    {
        L->exit = uint16_t(cell(xr.ccx(), xr.ccy()));
        L->boss_alive = 1;

        // pillars in the arena
        for(int y = xr.y0 + 2; y <= xr.y1 - 2; y += 3)
        {
            for(int x = xr.x0 + 2; x <= xr.x1 - 2; x += 4)
            {
                if(abs(x - xr.ccx()) > 1 || abs(y - xr.ccy()) > 1)
                {
                    set_t(x, y, T_STATUE);
                }
            }
        }
    }
    else
    {
        for(int attempt = 0; ; ++attempt)
        {
            int c = random_interior(xr);

            if(! near_door(c) || attempt > 30)
            {
                L->exit = uint16_t(c);
                break;
            }
        }

        L->terrain[L->exit] = T_STAIRS_DOWN;
        L->boss_alive = 0;
    }

    // Special rooms among the leaves (rooms with a single connection).
    bool vault_done = false;
    bool key_needed = false;

    for(int r = 0; r < room_count; ++r)
    {
        Room& room = rooms[r];

        if(room.special)
        {
            continue;
        }

        int links = 0;

        for(int o = 0; o < room_count; ++o)
        {
            links += adjacency[r][o];
        }

        if(links == 1 && ! boss)
        {
            int roll = rnd(100);

            if(! vault_done && roll < 30 && depth > 1)
            {
                make_vault(room, depth);
                vault_done = true;
                key_needed = true;
                continue;
            }
            else if(roll < 45)
            {
                // hidden room: its door is concealed
                room.special = true;

                for(int y = room.y0 - 1; y <= room.y1 + 1; ++y)
                {
                    for(int x = room.x0 - 1; x <= room.x1 + 1; ++x)
                    {
                        if(room.on_perimeter(x, y) && (get_t(x, y) == T_DOOR || get_t(x, y) == T_FLOOR))
                        {
                            set_t(x, y, T_SECRET_DOOR);
                        }
                    }
                }

                int c = random_free_cell_in(room);

                if(c >= 0)
                {
                    drop_item(c, random_item(depth + 1));
                }

                continue;
            }
            else if(roll < 60)
            {
                make_library(room);
                continue;
            }
            else if(roll < 70)
            {
                make_garden(room);
                continue;
            }
        }

        decorate_room(room, depth);
    }

    // Corridors: sometimes grassy.
    for(int i = 0; i < N; ++i)
    {
        if(L->terrain[i] == T_FLOOR && ! room_id[i] && chance(8))
        {
            L->terrain[i] = T_GRASS;
        }
    }

    if(! boss)
    {
        place_traps(depth);
    }

    // Items.
    auto random_room_cell = [&]() -> int {
        for(int attempt = 0; attempt < 60; ++attempt)
        {
            int r = rnd(room_count);

            if(rooms[r].special && r != entrance_room && r != exit_room)
            {
                continue;
            }

            int c = random_free_cell_in(rooms[r]);

            if(c >= 0)
            {
                return c;
            }
        }

        return -1;
    };

    if(! boss)
    {
        int count = rnd_range(3, 5);

        for(int i = 0; i < count; ++i)
        {
            int c = random_room_cell();

            if(c >= 0)
            {
                drop_item(c, random_item(depth));
            }
        }

        int golds = rnd_range(1, 3);

        for(int i = 0; i < golds; ++i)
        {
            int c = random_room_cell();

            if(c >= 0)
            {
                Item gold;
                gold.kind = IK_GOLD;
                gold.qty = uint16_t(rnd_range(5, 15) + depth * rnd_range(2, 5));
                drop_item(c, gold);
            }
        }

        // Progression items.
        Item up;
        up.kind = IK_SCROLL;
        up.sub = SC_UPGRADE;
        up.qty = 1;
        int c = random_room_cell();

        if(c >= 0 && (depth % 5 != 4 || chance(50)))
        {
            drop_item(c, up);
        }

        if(depth == 2 || depth == 4 || depth == 7 || depth == 9 || depth == 12 || depth == 14 || depth == 17 ||
           depth == 19)
        {
            Item str;
            str.kind = IK_POTION;
            str.sub = PO_STRENGTH;
            str.qty = 1;
            c = random_room_cell();

            if(c >= 0)
            {
                drop_item(c, str);
            }
        }

        if(depth % 2 == 0)
        {
            Item food;
            food.kind = IK_FOOD;
            food.sub = FO_RATION;
            food.qty = 1;
            c = random_room_cell();

            if(c >= 0)
            {
                drop_item(c, food);
            }
        }

        if(key_needed)
        {
            Item key;
            key.kind = IK_KEY;
            key.sub = uint8_t(depth);
            key.qty = 1;
            key.flags = IF_KNOWN;
            c = random_room_cell();

            if(c >= 0)
            {
                drop_item(c, key);
            }
            else
            {
                // no room for a key: unlock instead
                for(int i = 0; i < N; ++i)
                {
                    if(L->terrain[i] == T_LOCKED_DOOR)
                    {
                        L->terrain[i] = T_DOOR;
                    }
                }
            }
        }

        int mcount = 3 + depth / 3;

        if(mcount > 9)
        {
            mcount = 9;
        }

        place_monsters(depth, mcount, &er);
    }
    else
    {
        // The guardian waits in the arena.
        static const uint8_t bosses[4] = { M_SLIME_KING, M_GOLEM, M_LICH, M_WYRM };
        int bc = cell(xr.ccx(), xr.ccy() - 2);
        Monster& m = L->mons[0];
        m = make_monster(bosses[zone_of(depth)], bc, depth);
        m.state = MS_SLEEP;

        if(depth == 20)
        {
            // lava moat flavour around the arena edges
            for(int x = xr.x0; x <= xr.x1; ++x)
            {
                if(chance(50)) set_t(x, xr.y0, T_LIQUID);
                if(chance(50)) set_t(x, xr.y1, T_LIQUID);
            }
        }

        // A healing potion before the fight.
        Item heal;
        heal.kind = IK_POTION;
        heal.sub = PO_HEALING;
        heal.qty = 1;
        int c = random_free_cell_in(er);

        if(c >= 0)
        {
            drop_item(c, heal);
        }

        place_monsters(depth, 2, &xr);
    }

    L->spawn_timer = 0;
    L->generated = 1;
}

}

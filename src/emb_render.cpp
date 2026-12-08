// Emberdeep - rendering: tile map, sprites, HUD, animation.

#include "emb.h"
#include "emb_render.h"
#include "emb_gfx_ids.h"

#include "bn_core.h"
#include "bn_camera_ptr.h"
#include "bn_regular_bg_ptr.h"
#include "bn_regular_bg_item.h"
#include "bn_regular_bg_map_ptr.h"
#include "bn_regular_bg_map_item.h"
#include "bn_regular_bg_map_cell_info.h"
#include "bn_bg_tiles.h"
#include "bn_bg_palettes.h"
#include "bn_sprite_ptr.h"
#include "bn_sprite_text_generator.h"
#include "bn_optional.h"
#include "bn_vector.h"
#include "bn_memory.h"
#include "bn_fixed.h"

#include "common_variable_8x8_sprite_font.h"
#include "bn_sprite_items_spr_heroes.h"
#include "bn_sprite_items_spr_monsters.h"
#include "bn_sprite_items_spr_bosses.h"
#include "bn_sprite_items_spr_items.h"
#include "bn_sprite_items_spr_fx.h"
#include "bn_sprite_items_spr_selector.h"
#include "bn_regular_bg_tiles_items_bg_zone0.h"
#include "bn_regular_bg_tiles_items_bg_zone1.h"
#include "bn_regular_bg_tiles_items_bg_zone2.h"
#include "bn_regular_bg_tiles_items_bg_zone3.h"
#include "bn_regular_bg_tiles_items_bg_ui.h"
#include "bn_bg_palette_items_bg_palette.h"
#include "bn_sprite_palette_items_pal_text_white.h"
#include "bn_sprite_palette_items_pal_text_red.h"
#include "bn_sprite_palette_items_pal_text_green.h"
#include "bn_sprite_palette_items_pal_text_yellow.h"
#include "bn_sprite_palette_items_pal_text_grey.h"
#include "bn_sprite_palette_items_pal_text_cyan.h"
#include "bn_sprite_palette_items_pal_text_orange.h"

namespace emb
{

namespace
{

constexpr int MAP_CELLS = 64;
constexpr int UI_CELLS = 32;
constexpr int DIM = gfx::TILE_COUNT;

alignas(int) BN_DATA_EWRAM_BSS bn::regular_bg_map_cell map_cells[MAP_CELLS * MAP_CELLS];
alignas(int) BN_DATA_EWRAM_BSS bn::regular_bg_map_cell ui_cells[UI_CELLS * UI_CELLS];

const bn::sprite_palette_item& text_palette(int colour)
{
    switch(colour)
    {
    case TC_RED: return bn::sprite_palette_items::pal_text_red;
    case TC_GREEN: return bn::sprite_palette_items::pal_text_green;
    case TC_YELLOW: return bn::sprite_palette_items::pal_text_yellow;
    case TC_GREY: return bn::sprite_palette_items::pal_text_grey;
    case TC_CYAN: return bn::sprite_palette_items::pal_text_cyan;
    case TC_ORANGE: return bn::sprite_palette_items::pal_text_orange;
    default: return bn::sprite_palette_items::pal_text_white;
    }
}

struct Float
{
    bn::vector<bn::sprite_ptr, 4> sprites;
    int timer = 0;
};

struct Transient
{
    bn::optional<bn::sprite_ptr> sprite;
    int timer = 0;
};

struct MonsterView
{
    bn::optional<bn::sprite_ptr> sprite;
    bn::optional<bn::sprite_ptr> badge;
    bn::fixed x, y;
    int badge_kind = -1;
    int last_type = -1;
    int bump_dx = 0, bump_dy = 0, bump_t = 0;
};

struct Message
{
    bn::string<48> text;
    uint8_t colour = 0;
};

struct State
{
    bn::camera_ptr cam = bn::camera_ptr::create(0, 0);
    bn::regular_bg_map_item map_item = bn::regular_bg_map_item(map_cells[0], bn::size(MAP_CELLS, MAP_CELLS));
    bn::regular_bg_map_item ui_item = bn::regular_bg_map_item(ui_cells[0], bn::size(UI_CELLS, UI_CELLS));
    bn::optional<bn::regular_bg_ptr> map_bg;
    bn::optional<bn::regular_bg_map_ptr> map_map;
    bn::optional<bn::regular_bg_ptr> ui_bg;
    bn::optional<bn::regular_bg_map_ptr> ui_map;
    bn::sprite_text_generator text = bn::sprite_text_generator(common::variable_8x8_sprite_font);
    int zone = -1;

    bn::optional<bn::sprite_ptr> hero;
    bn::fixed hero_x, hero_y;
    int hero_bump_dx = 0, hero_bump_dy = 0, hero_bump_t = 0;
    int hero_cls = -1;

    MonsterView mons[MAX_MONS];
    bn::vector<bn::sprite_ptr, 32> items;
    bn::vector<bn::sprite_ptr, 36> effects;
    bn::vector<int, 36> effect_flames;
    Float floats[6];
    Transient transients[4];
    bn::optional<bn::sprite_ptr> cursor;

    bn::vector<bn::sprite_ptr, 20> hud_sprites;
    bn::vector<bn::sprite_ptr, 40> msg_sprites;
    Message messages[3];
    int message_timer = 0;
    bool messages_dirty = false;
    bool messages_forced = false;
    bool messages_visible = false;

    int focus = -1;
    int frame_counter = 0;
    bool world_hidden = false;
    bool hud_enabled = true;
};

State* st = nullptr;

bn::fixed world_x(int c)
{
    return cx(c) * 16 + 8 - 256;
}

bn::fixed world_y(int c)
{
    return cy(c) * 16 + 8 - 256;
}

bool wall_like(int t)
{
    return t == T_WALL || t == T_SECRET_DOOR || t == T_VOID;
}

uint32_t cell_hash(int c)
{
    uint32_t h = uint32_t(c) * 2654435761u ^ (uint32_t(g.depth) * 40503u);
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return h;
}

int tile_for(int c)
{
    const Level& L = lvl();
    int t = L.terrain[c];
    uint32_t h = cell_hash(c);

    switch(t)
    {
    case T_FLOOR:
    case T_TRAP_HIDDEN:
        return h % 9 == 0 ? gfx::TILE_FLOOR_ALT : (h % 23 == 1 ? gfx::TILE_FLOOR_ALT2 : gfx::TILE_FLOOR);
    case T_WALL:
    case T_SECRET_DOOR:
    case T_VOID:
    {
        int y = cy(c);

        if(y + 1 < H && ! wall_like(L.terrain[c + W]))
        {
            return h % 11 == 0 ? gfx::TILE_WALL_DECO : gfx::TILE_WALL_FACE;
        }

        return gfx::TILE_WALL_TOP;
    }
    case T_DOOR: return gfx::TILE_DOOR;
    case T_DOOR_OPEN: return gfx::TILE_DOOR_OPEN;
    case T_LOCKED_DOOR: return gfx::TILE_LOCKED_DOOR;
    case T_STAIRS_DOWN: return gfx::TILE_STAIRS_DOWN;
    case T_STAIRS_UP: return gfx::TILE_STAIRS_UP;
    case T_LIQUID: return ((h >> 4) + uint32_t(st->frame_counter / 40)) % 2 ? gfx::TILE_LIQUID2 : gfx::TILE_LIQUID;
    case T_GRASS: return gfx::TILE_GRASS;
    case T_TALL_GRASS: return gfx::TILE_TALL_GRASS;
    case T_TRAP: return gfx::TILE_TRAP;
    case T_TRAP_USED: return gfx::TILE_TRAP_USED;
    case T_STATUE: return gfx::TILE_STATUE;
    case T_EMBERS: return gfx::TILE_EMBERS;
    case T_PEDESTAL: return gfx::TILE_PEDESTAL;
    case T_BOOKSHELF: return gfx::TILE_BOOKSHELF;
    default: return gfx::TILE_FLOOR;
    }
}

void put_tile(int c, int tile)
{
    // 64x64 maps are four 32x32 screen blocks, so let Butano compute indexes.
    int x = cx(c) * 2, y = cy(c) * 2;
    int base = tile * 4;
    const bn::regular_bg_map_item& item = st->map_item;
    bn::regular_bg_map_cell_info info;

    info.set_tile_index(base);
    map_cells[item.cell_index(x, y)] = info.cell();
    info.set_tile_index(base + 1);
    map_cells[item.cell_index(x + 1, y)] = info.cell();
    info.set_tile_index(base + 2);
    map_cells[item.cell_index(x, y + 1)] = info.cell();
    info.set_tile_index(base + 3);
    map_cells[item.cell_index(x + 1, y + 1)] = info.cell();
}

bool monster_shown(const Monster& m)
{
    return m.alive() && (world.visible[m.pos] || g.hero.mindsight);
}

bn::fixed approach(bn::fixed v, bn::fixed target, bn::fixed step)
{
    if(v < target)
    {
        v += step;
        return v > target ? target : v;
    }

    if(v > target)
    {
        v -= step;
        return v < target ? target : v;
    }

    return v;
}

void update_camera()
{
    bn::fixed tx, ty;

    if(st->focus == -2)
    {
        return;  // manual camera (title screen)
    }

    if(st->focus >= 0)
    {
        tx = world_x(st->focus);
        ty = world_y(st->focus);
    }
    else
    {
        tx = st->hero_x;
        ty = st->hero_y;
    }

    ty += 4;  // the HUD at the bottom is taller than the one at the top

    if(tx < -136) tx = -136;
    if(tx > 136) tx = 136;
    if(ty < -176) ty = -176;
    if(ty > 180) ty = 180;

    st->cam.set_position(tx, ty);
}

void set_ui_cell(int x, int y, int tile)
{
    bn::regular_bg_map_cell_info info;
    info.set_tile_index(tile);
    ui_cells[y * UI_CELLS + x] = info.cell();
}

void rebuild_messages()
{
    st->msg_sprites.clear();
    st->messages_dirty = false;

    if(! st->hud_enabled)
    {
        return;
    }
    int lines = 0;

    for(const Message& m : st->messages)
    {
        lines += ! m.text.empty();
    }

    bool show = (st->message_timer > 0 || st->messages_forced) && lines && st->hud_enabled;

    for(int y = 17; y < 20; ++y)
    {
        for(int x = 0; x < 30; ++x)
        {
            set_ui_cell(x, y, show && y >= 20 - lines ? gfx::UI_BLACK : gfx::UI_EMPTY);
        }
    }

    st->ui_map->reload_cells_ref();
    st->messages_visible = show;

    if(! show)
    {
        return;
    }

    int row = 0;

    for(const Message& m : st->messages)
    {
        if(m.text.empty())
        {
            continue;
        }

        int line = 3 - lines + row;
        st->text.set_palette_item(text_palette(m.colour));
        st->text.generate(-116, 60 + line * 8 - 8 + 8, m.text, st->msg_sprites);
        ++row;
    }

    st->text.set_palette_item(bn::sprite_palette_items::pal_text_white);
}

void push_line(const bn::string_view& text, int colour)
{
    st->messages[0] = st->messages[1];
    st->messages[1] = st->messages[2];
    st->messages[2].text = bn::string<48>(text.substr(0, bn::min(text.size(), 47)));
    st->messages[2].colour = uint8_t(colour);
    st->message_timer = 200;
    st->messages_dirty = true;
}

}  // namespace

void msg(const bn::string_view& text, int colour)
{
    if(! st)
    {
        return;
    }

    // Wrap long messages at a space.
    bn::string_view rest = text;

    while(! rest.empty())
    {
        if(st->text.width(rest) <= 230)
        {
            push_line(rest, colour);
            break;
        }

        int cut = rest.size() - 1;

        while(cut > 0 && (rest[cut] != ' ' || st->text.width(rest.substr(0, cut)) > 230))
        {
            --cut;
        }

        if(cut <= 0)
        {
            cut = bn::min(rest.size(), 30);
        }

        push_line(rest.substr(0, cut), colour);
        rest = rest.substr(cut + (rest[cut] == ' ' ? 1 : 0));
    }
}

namespace render
{

bn::sprite_text_generator& text_generator()
{
    return st->text;
}

const bn::sprite_palette_item& palette_for(int colour)
{
    return text_palette(colour);
}

bn::camera_ptr& camera()
{
    return st->cam;
}

void ui_cell(int x, int y, int tile)
{
    set_ui_cell(x, y, tile);
}

void ui_reload()
{
    st->ui_map->reload_cells_ref();
}

void ui_panel(int x0, int y0, int w, int h)
{
    int x1 = x0 + w - 1, y1 = y0 + h - 1;

    for(int y = y0; y <= y1; ++y)
    {
        for(int x = x0; x <= x1; ++x)
        {
            int t = gfx::UI_FILL;

            if(y == y0)
            {
                t = x == x0 ? gfx::UI_TL : x == x1 ? gfx::UI_TR : gfx::UI_T;
            }
            else if(y == y1)
            {
                t = x == x0 ? gfx::UI_BL : x == x1 ? gfx::UI_BR : gfx::UI_B;
            }
            else if(x == x0)
            {
                t = gfx::UI_L;
            }
            else if(x == x1)
            {
                t = gfx::UI_R;
            }

            set_ui_cell(x, y, t);
        }
    }
}

void ui_clear()
{
    for(int y = 0; y < 20; ++y)
    {
        for(int x = 0; x < 30; ++x)
        {
            set_ui_cell(x, y, gfx::UI_EMPTY);
        }
    }

    st->messages_dirty = true;
}

void set_hud_enabled(bool enabled)
{
    st->hud_enabled = enabled;

    if(! enabled)
    {
        st->hud_sprites.clear();
        st->msg_sprites.clear();
    }

    st->messages_dirty = true;
}

void force_messages(bool force)
{
    st->messages_forced = force;
    st->messages_dirty = true;
}

void clear_messages()
{
    for(Message& m : st->messages)
    {
        m.text.clear();
    }

    st->messages_dirty = true;
}

void init()
{
    bn::bg_palettes::set_transparent_color(bn::color(0, 0, 0));
    st = new State();
    st->text.set_bg_priority(0);
    st->text.set_palette_item(bn::sprite_palette_items::pal_text_white);

    bn::memory::clear(UI_CELLS * UI_CELLS, ui_cells[0]);
    bn::bg_tiles::set_allow_offset(false);
    bn::regular_bg_item ui_bg_item(bn::regular_bg_tiles_items::bg_ui, bn::bg_palette_items::bg_palette,
                                   st->ui_item);
    st->ui_bg = ui_bg_item.create_bg(8, 48);
    st->ui_bg->set_priority(1);
    st->ui_map = st->ui_bg->map();
    bn::bg_tiles::set_allow_offset(true);
}

void set_zone(int zone)
{
    if(zone == st->zone && st->map_bg)
    {
        return;
    }

    st->zone = zone;
    st->map_map.reset();
    st->map_bg.reset();
    bn::memory::clear(MAP_CELLS * MAP_CELLS, map_cells[0]);

    const bn::regular_bg_tiles_item* tiles = &bn::regular_bg_tiles_items::bg_zone0;

    switch(zone)
    {
    case 1: tiles = &bn::regular_bg_tiles_items::bg_zone1; break;
    case 2: tiles = &bn::regular_bg_tiles_items::bg_zone2; break;
    case 3: tiles = &bn::regular_bg_tiles_items::bg_zone3; break;
    default: break;
    }

    bn::bg_tiles::set_allow_offset(false);
    bn::regular_bg_item item(*tiles, bn::bg_palette_items::bg_palette, st->map_item);
    st->map_bg = item.create_bg(0, 0);
    st->map_bg->set_priority(3);
    st->map_bg->set_camera(st->cam);
    st->map_map = st->map_bg->map();
    bn::bg_tiles::set_allow_offset(true);
}

void refresh_map()
{
    const Level& L = lvl();

    for(int c = 0; c < N; ++c)
    {
        int tile;

        if(! L.is_seen(c))
        {
            tile = 0;
        }
        else
        {
            tile = tile_for(c);

            if(! world.visible[c])
            {
                tile += DIM;
            }
        }

        put_tile(c, tile);
    }

    st->map_map->reload_cells_ref();
}

void refresh_entities()
{
    const Hero& h = g.hero;

    if(! st->hero || st->hero_cls != h.cls)
    {
        st->hero = bn::sprite_items::spr_heroes.create_sprite(world_x(h.pos), world_y(h.pos) - 2, h.cls * 2);
        st->hero->set_camera(st->cam);
        st->hero->set_bg_priority(2);
        st->hero->set_z_order(-2);
        st->hero_x = world_x(h.pos);
        st->hero_y = world_y(h.pos);
        st->hero_cls = h.cls;
    }

    st->hero->set_horizontal_flip(h.facing_left);

    for(int i = 0; i < MAX_MONS; ++i)
    {
        const Monster& m = lvl().mons[i];
        MonsterView& v = st->mons[i];

        if(! monster_shown(m))
        {
            v.sprite.reset();
            v.badge.reset();
            v.badge_kind = -1;
            continue;
        }

        bool boss = m.info().flags & MF_BOSS;

        if(! v.sprite || v.last_type != m.type)
        {
            v.x = world_x(m.pos);
            v.y = world_y(m.pos);

            if(boss)
            {
                v.sprite = bn::sprite_items::spr_bosses.create_sprite(v.x, v.y - 8, (m.type - M_SLIME_KING) * 2);
            }
            else
            {
                v.sprite = bn::sprite_items::spr_monsters.create_sprite(v.x, v.y - 1, m.type * 2);
            }

            v.sprite->set_camera(st->cam);
            v.sprite->set_bg_priority(2);
            v.sprite->set_z_order(0);
            v.last_type = m.type;
        }

        v.sprite->set_visible(! st->world_hidden);

        if(cx(m.pos) * 16 + 8 - 256 < v.x)
        {
            v.sprite->set_horizontal_flip(true);
        }
        else if(cx(m.pos) * 16 + 8 - 256 > v.x)
        {
            v.sprite->set_horizontal_flip(false);
        }

        int badge = m.state == MS_SLEEP ? gfx::FX_SLEEP : (m.alerted > 20 ? gfx::FX_ALERT : (m.frozen ? gfx::FX_WEB : -1));

        if(badge != v.badge_kind)
        {
            v.badge.reset();
            v.badge_kind = badge;

            if(badge >= 0)
            {
                v.badge = bn::sprite_items::spr_fx.create_sprite(v.x + 6, v.y - 10, badge);
                v.badge->set_camera(st->cam);
                v.badge->set_bg_priority(2);
                v.badge->set_z_order(-3);
            }
        }
    }

    // ground items
    st->items.clear();

    for(const GroundItem& gi : lvl().items)
    {
        if(gi.item.kind == IK_NONE || ! world.visible[gi.pos] || st->items.full())
        {
            continue;
        }

        bn::sprite_ptr s = bn::sprite_items::spr_items.create_sprite(world_x(gi.pos), world_y(gi.pos),
                                                                      item_icon(gi.item));
        s.set_camera(st->cam);
        s.set_bg_priority(2);
        s.set_z_order(5);
        s.set_visible(! st->world_hidden);
        st->items.push_back(bn::move(s));
    }

    // fire and gas
    st->effects.clear();
    st->effect_flames.clear();

    for(int c = 0; c < N && ! st->effects.full(); ++c)
    {
        if(! world.visible[c])
        {
            continue;
        }

        int fx = -1;

        if(world.fire[c])
        {
            fx = gfx::FX_FLAME0;
        }
        else if(world.gas_para[c] > 3)
        {
            fx = gfx::FX_GAS1;
        }
        else if(world.gas_toxic[c] > 3)
        {
            fx = gfx::FX_GAS0;
        }

        if(fx < 0)
        {
            continue;
        }

        bn::sprite_ptr s = bn::sprite_items::spr_fx.create_sprite(world_x(c), world_y(c), fx);
        s.set_camera(st->cam);
        s.set_bg_priority(2);
        s.set_z_order(-1);
        s.set_visible(! st->world_hidden);
        st->effect_flames.push_back(fx == gfx::FX_FLAME0 ? 1 : 0);
        st->effects.push_back(bn::move(s));
    }
}

void refresh_hud()
{
    const Hero& h = g.hero;
    st->hud_sprites.clear();

    if(! st->hud_enabled)
    {
        return;
    }

    // top two rows
    for(int x = 0; x < 30; ++x)
    {
        set_ui_cell(x, 0, gfx::UI_BLACK);
        set_ui_cell(x, 1, gfx::UI_BLACK);
    }

    constexpr int bar_cells = 8;
    int hp_px = h.max_hp > 0 ? (h.hp * bar_cells * 8 + h.max_hp - 1) / h.max_hp : 0;
    int xp_px = (h.xp * bar_cells * 8) / xp_needed(h.level);

    for(int i = 0; i < bar_cells; ++i)
    {
        int fill = hp_px - i * 8;
        fill = fill < 0 ? 0 : fill > 8 ? 8 : fill;
        set_ui_cell(1 + i, 0, gfx::UI_HP0 + fill);
        int xf = xp_px - i * 8;
        xf = xf < 0 ? 0 : xf > 8 ? 8 : xf;
        set_ui_cell(1 + i, 1, gfx::UI_XP0 + xf);
    }

    st->ui_map->reload_cells_ref();

    bn::sprite_text_generator& t = st->text;
    t.set_left_alignment();

    bn::string<32> hp;
    hp.append(bn::to_string<6>(h.hp));
    hp.append('/');
    hp.append(bn::to_string<6>(h.max_hp));
    t.set_palette_item(text_palette(h.hp * 4 <= h.max_hp ? TC_RED : TC_WHITE));
    t.generate(-46, -76, hp, st->hud_sprites);

    bn::string<32> info("D");
    info.append(bn::to_string<4>(g.depth));
    info.append("  Lv");
    info.append(bn::to_string<4>(h.level));
    t.set_palette_item(text_palette(TC_GREY));
    t.generate(14, -76, info, st->hud_sprites);

    bn::string<16> gold("$");
    gold.append(bn::to_string<8>(h.gold));
    t.set_palette_item(text_palette(TC_YELLOW));
    t.generate(78, -76, gold, st->hud_sprites);

    // status line
    bn::string<48> status;
    int colour = TC_WHITE;

    if(h.hunger >= STARVING) { status.append("Starving "); colour = TC_RED; }
    else if(h.hunger >= HUNGRY) { status.append("Hungry "); colour = TC_YELLOW; }
    if(h.poison) { status.append("Poison "); colour = TC_GREEN; }
    if(h.burning) { status.append("Burning "); colour = TC_ORANGE; }
    if(h.paralysed) { status.append("Paralysed "); colour = TC_CYAN; }
    if(h.haste) { status.append("Swift "); }
    if(h.invisible) { status.append("Hidden "); }
    if(h.mindsight) { status.append("Mindsight "); }

    if(! status.empty())
    {
        t.set_palette_item(text_palette(colour));
        t.generate(-46, -68, status, st->hud_sprites);
    }

    t.set_palette_item(text_palette(TC_WHITE));
}

void frame()
{
    ++st->frame_counter;
    const Hero& h = g.hero;

    // liquids shimmer
    if(st->frame_counter % 40 == 0 && st->map_map && ! st->world_hidden)
    {
        bool any = false;

        for(int c = 0; c < N; ++c)
        {
            if(lvl().terrain[c] == T_LIQUID && lvl().is_seen(c))
            {
                put_tile(c, tile_for(c) + (world.visible[c] ? 0 : DIM));
                any = true;
            }
        }

        if(any)
        {
            st->map_map->reload_cells_ref();
        }
    }

    // hero
    if(st->hero)
    {
        st->hero_x = approach(st->hero_x, world_x(h.pos), 4);
        st->hero_y = approach(st->hero_y, world_y(h.pos), 4);
        bn::fixed bx = 0, by = 0;

        if(st->hero_bump_t)
        {
            int t = st->hero_bump_t > 3 ? 7 - st->hero_bump_t : st->hero_bump_t;
            bx = st->hero_bump_dx * t * 2;
            by = st->hero_bump_dy * t * 2;
            --st->hero_bump_t;
        }

        st->hero->set_position(st->hero_x + bx, st->hero_y - 2 + by);
        int anim = (st->frame_counter / 24) % 2;
        st->hero->set_tiles(bn::sprite_items::spr_heroes.tiles_item(), h.cls * 2 + anim);
        st->hero->set_visible(! st->world_hidden && ! (h.invisible && (st->frame_counter & 4)));
    }

    // monsters
    for(int i = 0; i < MAX_MONS; ++i)
    {
        MonsterView& v = st->mons[i];

        if(! v.sprite)
        {
            continue;
        }

        const Monster& m = lvl().mons[i];

        if(! m.alive())
        {
            v.sprite.reset();
            v.badge.reset();
            continue;
        }

        v.x = approach(v.x, world_x(m.pos), 4);
        v.y = approach(v.y, world_y(m.pos), 4);
        bn::fixed bx = 0, by = 0;

        if(v.bump_t)
        {
            int t = v.bump_t > 3 ? 7 - v.bump_t : v.bump_t;
            bx = v.bump_dx * t * 2;
            by = v.bump_dy * t * 2;
            --v.bump_t;
        }

        bool boss = m.info().flags & MF_BOSS;
        int anim = (st->frame_counter / (m.frozen ? 1000 : 20) + i) % 2;

        if(boss)
        {
            v.sprite->set_position(v.x + bx, v.y - 8 + by);
            v.sprite->set_tiles(bn::sprite_items::spr_bosses.tiles_item(), (m.type - M_SLIME_KING) * 2 + anim);
        }
        else
        {
            v.sprite->set_position(v.x + bx, v.y - 1 + by);
            v.sprite->set_tiles(bn::sprite_items::spr_monsters.tiles_item(), m.type * 2 + anim);
        }

        if(v.badge)
        {
            v.badge->set_position(v.x + 6, v.y - (boss ? 22 : 12) - ((st->frame_counter / 16) % 2));
            v.badge->set_visible(! st->world_hidden);
        }
    }

    // flames flicker
    if(st->frame_counter % 8 == 0)
    {
        int idx = 0;

        for(bn::sprite_ptr& s : st->effects)
        {
            if(st->effect_flames[idx])
            {
                s.set_tiles(bn::sprite_items::spr_fx.tiles_item(),
                            gfx::FX_FLAME0 + ((st->frame_counter / 8 + idx) % 2));
            }

            ++idx;
        }
    }

    // floating texts
    for(Float& f : st->floats)
    {
        if(! f.timer)
        {
            continue;
        }

        --f.timer;

        if(f.timer == 0)
        {
            f.sprites.clear();
            continue;
        }

        if(f.timer % 2 == 0)
        {
            for(bn::sprite_ptr& s : f.sprites)
            {
                s.set_y(s.y() - 1);
            }
        }
    }

    for(Transient& t : st->transients)
    {
        if(t.timer && --t.timer == 0)
        {
            t.sprite.reset();
        }
    }

    // messages fade out
    if(st->message_timer > 0)
    {
        --st->message_timer;

        if(st->message_timer == 0)
        {
            st->messages_dirty = true;
        }
    }

    if(st->messages_dirty)
    {
        rebuild_messages();
    }

    update_camera();
    bn::core::update();
}

void wait_frames(int frames)
{
    for(int i = 0; i < frames; ++i)
    {
        frame();
    }
}

void snap_camera()
{
    st->hero_x = world_x(g.hero.pos);
    st->hero_y = world_y(g.hero.pos);

    for(int i = 0; i < MAX_MONS; ++i)
    {
        const Monster& m = lvl().mons[i];
        st->mons[i].x = world_x(m.pos);
        st->mons[i].y = world_y(m.pos);
    }

    update_camera();
}

bool animating()
{
    if(st->hero_x != world_x(g.hero.pos) || st->hero_y != world_y(g.hero.pos))
    {
        return true;
    }

    for(int i = 0; i < MAX_MONS; ++i)
    {
        const MonsterView& v = st->mons[i];
        const Monster& m = lvl().mons[i];

        if(v.sprite && m.alive() && (v.x != world_x(m.pos) || v.y != world_y(m.pos)))
        {
            return true;
        }
    }

    return false;
}

void bump(int who, int target_pos)
{
    if(st->world_hidden)
    {
        return;
    }

    if(who < 0)
    {
        // let any slide finish first so the lunge starts from the right place
        for(int i = 0; i < 6 && animating(); ++i)
        {
            frame();
        }

        st->hero_bump_dx = cx(target_pos) > cx(g.hero.pos) ? 1 : cx(target_pos) < cx(g.hero.pos) ? -1 : 0;
        st->hero_bump_dy = cy(target_pos) > cy(g.hero.pos) ? 1 : cy(target_pos) < cy(g.hero.pos) ? -1 : 0;

        if(st->hero_bump_dx)
        {
            g.hero.facing_left = st->hero_bump_dx < 0;
            st->hero->set_horizontal_flip(g.hero.facing_left);
        }

        st->hero_bump_t = 6;
        wait_frames(4);
        return;
    }

    const Monster& m = lvl().mons[who];

    if(! world.visible[m.pos])
    {
        return;
    }

    refresh_entities();
    MonsterView& v = st->mons[who];

    for(int i = 0; i < 6 && animating(); ++i)
    {
        frame();
    }

    v.bump_dx = cx(target_pos) > cx(m.pos) ? 1 : cx(target_pos) < cx(m.pos) ? -1 : 0;
    v.bump_dy = cy(target_pos) > cy(m.pos) ? 1 : cy(target_pos) < cy(m.pos) ? -1 : 0;

    if(v.sprite && v.bump_dx)
    {
        v.sprite->set_horizontal_flip(v.bump_dx < 0);
    }

    v.bump_t = 6;
    wait_frames(5);
}

void projectile(int from, int to, int fx_index)
{
    if(st->world_hidden || (! world.visible[from] && ! world.visible[to]) || from == to)
    {
        return;
    }

    refresh_entities();

    for(int i = 0; i < 6 && animating(); ++i)
    {
        frame();
    }

    bn::fixed x = world_x(from), y = world_y(from);
    bn::fixed tx = world_x(to), ty = world_y(to);
    bn::sprite_ptr s = bn::sprite_items::spr_fx.create_sprite(x, y, fx_index);
    s.set_camera(st->cam);
    s.set_bg_priority(2);
    s.set_z_order(-4);
    int dist = bn::max(abs((tx - x).integer()), abs((ty - y).integer()));
    int steps = bn::max(1, dist / 7);

    for(int i = 1; i <= steps; ++i)
    {
        s.set_position(x + (tx - x) * i / steps, y + (ty - y) * i / steps);
        frame();
    }
}

void float_text(int pos, const bn::string_view& text, int colour)
{
    if(! world.visible[pos] || st->world_hidden)
    {
        return;
    }

    Float* slot = &st->floats[0];

    for(Float& f : st->floats)
    {
        if(! f.timer)
        {
            slot = &f;
            break;
        }

        if(f.timer < slot->timer)
        {
            slot = &f;
        }
    }

    slot->sprites.clear();
    bn::sprite_text_generator& t = st->text;
    t.set_center_alignment();
    t.set_palette_item(text_palette(colour));
    t.set_bg_priority(1);

    // stack numbers that land on the same spot
    int offset = 0;

    for(const Float& f : st->floats)
    {
        if(&f != slot && f.timer > 30 && ! f.sprites.empty() &&
           f.sprites[0].camera().has_value() && abs((f.sprites[0].x() - world_x(pos)).integer()) < 20)
        {
            offset -= 8;
        }
    }

    t.generate(world_x(pos), world_y(pos) - 12 + offset, text, slot->sprites);
    t.set_bg_priority(0);
    t.set_left_alignment();
    t.set_palette_item(text_palette(TC_WHITE));

    for(bn::sprite_ptr& s : slot->sprites)
    {
        s.set_camera(st->cam);
    }

    slot->timer = 40;
}

void flash_cell(int pos, int fx_index, int frames)
{
    if(! world.visible[pos] || st->world_hidden)
    {
        return;
    }

    for(Transient& t : st->transients)
    {
        if(! t.timer)
        {
            t.sprite = bn::sprite_items::spr_fx.create_sprite(world_x(pos), world_y(pos), fx_index);
            t.sprite->set_camera(st->cam);
            t.sprite->set_bg_priority(2);
            t.sprite->set_z_order(-5);
            t.timer = frames;
            return;
        }
    }
}

void monster_died(int index)
{
    MonsterView& v = st->mons[index];

    if(v.sprite)
    {
        for(int i = 0; i < 8; ++i)
        {
            v.sprite->set_visible(i % 2);
            frame();
        }
    }

    v.sprite.reset();
    v.badge.reset();
    v.badge_kind = -1;
}

void hide_world(bool hidden)
{
    st->world_hidden = hidden;

    if(st->hero)
    {
        st->hero->set_visible(! hidden);
    }

    for(MonsterView& v : st->mons)
    {
        if(v.sprite)
        {
            v.sprite->set_visible(! hidden);
        }

        if(v.badge)
        {
            v.badge->set_visible(! hidden);
        }
    }

    for(bn::sprite_ptr& s : st->items)
    {
        s.set_visible(! hidden);
    }

    for(bn::sprite_ptr& s : st->effects)
    {
        s.set_visible(! hidden);
    }

    for(Float& f : st->floats)
    {
        f.sprites.clear();
        f.timer = 0;
    }

    if(st->map_bg)
    {
        st->map_bg->set_visible(! hidden);
    }

    if(! hidden)
    {
        refresh_entities();
    }
}

void release_world()
{
    st->hero.reset();
    st->hero_cls = -1;

    for(MonsterView& v : st->mons)
    {
        v.sprite.reset();
        v.badge.reset();
        v.badge_kind = -1;
    }

    st->items.clear();
    st->effects.clear();
    st->effect_flames.clear();
    st->cursor.reset();

    for(Float& f : st->floats)
    {
        f.sprites.clear();
        f.timer = 0;
    }

    st->map_map.reset();
    st->map_bg.reset();
    st->zone = -1;
}

void set_cursor(int pos)
{
    if(pos < 0)
    {
        st->cursor.reset();
        return;
    }

    if(! st->cursor)
    {
        st->cursor = bn::sprite_items::spr_fx.create_sprite(world_x(pos), world_y(pos), gfx::FX_CURSOR);
        st->cursor->set_camera(st->cam);
        st->cursor->set_bg_priority(2);
        st->cursor->set_z_order(-6);
    }

    st->cursor->set_position(world_x(pos), world_y(pos));
}

void focus_camera(int pos)
{
    st->focus = pos;
}

void show_messages(bool show)
{
    force_messages(show);
}

}

}

// Emberdeep - menus, inventory and the main input loop.

#include "emb.h"
#include "emb_render.h"
#include "emb_gfx_ids.h"

#include "bn_core.h"
#include "bn_keypad.h"
#include "bn_sprite_ptr.h"
#include "bn_sprite_text_generator.h"
#include "bn_vector.h"
#include "bn_optional.h"
#include "bn_string.h"
#include "bn_memory.h"
#include "bn_timer.h"
#include "bn_sprite_double_size_mode.h"

#include "bn_sprite_items_spr_heroes.h"
#include "bn_sprite_items_spr_items.h"
#include "bn_sprite_items_spr_selector.h"

namespace emb::ui
{

namespace
{

using TextSprites = bn::vector<bn::sprite_ptr, 64>;

void text(TextSprites& out, int x, int y, const bn::string_view& s, int colour = TC_WHITE, bool centre = false)
{
    bn::sprite_text_generator& t = render::text_generator();
    t.set_palette_item(render::palette_for(colour));

    if(centre)
    {
        t.set_center_alignment();
    }
    else
    {
        t.set_left_alignment();
    }

    if(! out.full())
    {
        t.generate(x, y, s, out);
    }

    t.set_left_alignment();
    t.set_palette_item(render::palette_for(TC_WHITE));
}

// Word-wrap into lines no wider than max_w pixels. Returns number of lines drawn.
int wrapped(TextSprites& out, int x, int y, const bn::string_view& s, int max_w, int colour, int max_lines)
{
    bn::sprite_text_generator& t = render::text_generator();
    bn::string_view rest = s;
    int lines = 0;

    while(! rest.empty() && lines < max_lines)
    {
        int cut = rest.size();

        if(t.width(rest) > max_w)
        {
            cut = rest.size() - 1;

            while(cut > 0 && (rest[cut] != ' ' || t.width(rest.substr(0, cut)) > max_w))
            {
                --cut;
            }

            if(cut <= 0)
            {
                cut = bn::min(rest.size(), 16);
            }
        }

        text(out, x, y + lines * 9, rest.substr(0, cut), colour);
        ++lines;
        rest = rest.substr(cut);

        while(! rest.empty() && rest[0] == ' ')
        {
            rest = rest.substr(1);
        }
    }

    return lines;
}

void frame()
{
    render::frame();
}

bool any_dir_held()
{
    return bn::keypad::up_held() || bn::keypad::down_held() || bn::keypad::left_held() || bn::keypad::right_held();
}

bool any_dir_pressed()
{
    return bn::keypad::up_pressed() || bn::keypad::down_pressed() || bn::keypad::left_pressed() ||
           bn::keypad::right_pressed();
}

void held_dir(int& dx, int& dy)
{
    dx = int(bn::keypad::right_held()) - int(bn::keypad::left_held());
    dy = int(bn::keypad::down_held()) - int(bn::keypad::up_held());
}

// Simple menu repeat for the D-pad inside menus.
struct MenuRepeat
{
    int timer = 0;

    void dir(int& dx, int& dy)
    {
        dx = dy = 0;

        if(any_dir_pressed())
        {
            held_dir(dx, dy);
            timer = 14;
            return;
        }

        if(any_dir_held())
        {
            if(--timer <= 0)
            {
                held_dir(dx, dy);
                timer = 5;
            }
        }
    }
};

int choose(const char* const* options, int count, int x0, int y0, int w, int start = 0)
{
    // A small vertical option list inside a panel. Returns index or -1 on B.
    render::ui_panel(x0, y0, w, count + 2);
    render::ui_reload();
    int sel = start;
    MenuRepeat rep;

    while(true)
    {
        TextSprites ts;

        for(int i = 0; i < count; ++i)
        {
            int y = -80 + (y0 + 1 + i) * 8 + 4;
            bn::string<32> s(i == sel ? "> " : "  ");
            s.append(options[i]);
            text(ts, -120 + x0 * 8 + 6, y, s, i == sel ? TC_YELLOW : TC_WHITE);
        }

        while(true)
        {
            frame();
            int dx, dy;
            rep.dir(dx, dy);

            if(dy)
            {
                sel = (sel + dy + count) % count;
                break;
            }

            if(bn::keypad::a_pressed())
            {
                return sel;
            }

            if(bn::keypad::b_pressed())
            {
                return -1;
            }
        }
    }
}

void wait_for_a()
{
    while(true)
    {
        frame();

        if(bn::keypad::a_pressed() || bn::keypad::start_pressed())
        {
            return;
        }
    }
}

// ---------------------------------------------------------------------------
// Inventory
// ---------------------------------------------------------------------------

enum InvMode { INV_NORMAL, INV_UPGRADE, INV_IDENTIFY };

struct InvResult
{
    enum Kind { NONE, THROW, ZAP, DONE } kind = NONE;
    int index = -1;
};

Item* inv_item(int slot)
{
    Hero& h = g.hero;

    if(slot == 0) return &h.weapon;
    if(slot == 1) return &h.armor;
    if(slot == 2) return &h.ring;
    return &h.bag[slot - 3];
}

int slot_x(int slot)
{
    return slot < 3 ? -100 + slot * 24 : -100 + ((slot - 3) % 5) * 24;
}

int slot_y(int slot)
{
    return slot < 3 ? -44 : -12 + ((slot - 3) / 5) * 24;
}

bool slot_allowed(int slot, InvMode mode)
{
    const Item& it = *inv_item(slot);

    if(it.empty())
    {
        return false;
    }

    if(mode == INV_UPGRADE)
    {
        return it.kind == IK_WEAPON || it.kind == IK_ARMOR || it.kind == IK_WAND || it.kind == IK_RING;
    }

    if(mode == INV_IDENTIFY)
    {
        if(it.kind == IK_WEAPON || it.kind == IK_ARMOR)
        {
            return ! (it.flags & IF_KNOWN);
        }

        if(it.kind == IK_POTION || it.kind == IK_SCROLL)
        {
            return ! item_known(it);
        }

        if(it.kind == IK_WAND || it.kind == IK_RING)
        {
            return ! item_known(it) || ! (it.flags & IF_KNOWN);
        }

        return false;
    }

    return true;
}

void draw_inventory_frame()
{
    render::ui_panel(0, 0, 30, 20);

    for(int s = 0; s < 3 + BAG_SIZE; ++s)
    {
        int cx0 = (slot_x(s) + 120 - 12) / 8;
        int cy0 = (slot_y(s) + 80 - 12) / 8;

        for(int y = 0; y < 3; ++y)
        {
            for(int x = 0; x < 3; ++x)
            {
                render::ui_cell(cx0 + x, cy0 + y, gfx::UI_HL);
            }
        }
    }

    render::ui_reload();
}

void stats_text(TextSprites& ts, int x, int y)
{
    const Hero& h = g.hero;
    bn::string<40> s("Str ");
    s.append(bn::to_string<4>(h.str));
    s.append("   HP ");
    s.append(bn::to_string<4>(h.hp));
    s.append('/');
    s.append(bn::to_string<4>(h.max_hp));
    text(ts, x, y, s, TC_GREY);

    s = "Acc ";
    s.append(bn::to_string<4>(hero_accuracy()));
    s.append("   Eva ");
    s.append(bn::to_string<4>(hero_evasion()));
    text(ts, x, y + 9, s, TC_GREY);

    int lo, hi;
    hero_damage_range(lo, hi);
    s = "Dmg ";
    s.append(bn::to_string<4>(lo));
    s.append('-');
    s.append(bn::to_string<4>(hi));
    s.append("  Arm 0-");
    s.append(bn::to_string<4>(hero_max_dr()));
    text(ts, x, y + 18, s, TC_GREY);
}

int action_menu(const Item& it, bool equipped, int slot, const char** labels, int* codes)
{
    // codes: 1 use, 2 equip, 3 unequip, 4 throw, 5 drop, 6 quick, 7 zap
    int n = 0;
    (void) slot;

    if(equipped)
    {
        labels[n] = "Unequip"; codes[n++] = 3;
        return n;
    }

    switch(it.kind)
    {
    case IK_WEAPON:
    case IK_ARMOR:
    case IK_RING:
        labels[n] = "Equip"; codes[n++] = 2;
        break;
    case IK_POTION:
        labels[n] = "Drink"; codes[n++] = 1;
        labels[n] = "Throw"; codes[n++] = 4;
        break;
    case IK_SCROLL:
        labels[n] = "Read"; codes[n++] = 1;
        break;
    case IK_FOOD:
        labels[n] = "Eat"; codes[n++] = 1;
        break;
    case IK_WAND:
        labels[n] = "Zap"; codes[n++] = 7;
        labels[n] = "Quick slot"; codes[n++] = 6;
        break;
    case IK_THROWN:
        labels[n] = "Throw"; codes[n++] = 4;
        labels[n] = "Quick slot"; codes[n++] = 6;
        break;
    default:
        break;
    }

    if(it.kind == IK_WEAPON)
    {
        labels[n] = "Throw"; codes[n++] = 4;
    }

    labels[n] = "Drop"; codes[n++] = 5;
    return n;
}

InvResult inventory(InvMode mode, int& chosen_ref);

void scroll_with_item(int bag_index)
{
    Item& s = g.hero.bag[bag_index];
    g.scroll_known |= uint8_t(1 << s.sub);
    msg(s.sub == SC_UPGRADE ? "Choose an item to upgrade." : "Choose an item to identify.", TC_CYAN);
    int ref = -1;
    inventory(s.sub == SC_UPGRADE ? INV_UPGRADE : INV_IDENTIFY, ref);

    // the scroll may have moved? it cannot: selection mode never changes the bag
    if(ref >= 3)
    {
        ref -= 3;
    }
    else if(ref >= 0)
    {
        ref += 100;
    }

    hero_apply_scroll_target(bag_index, ref);
}

InvResult inventory(InvMode mode, int& chosen_ref)
{
    InvResult result;
    render::hide_world(true);
    render::set_hud_enabled(false);
    draw_inventory_frame();

    int sel = 3;

    if(mode != INV_NORMAL)
    {
        for(int s = 0; s < 3 + BAG_SIZE; ++s)
        {
            if(slot_allowed(s, mode))
            {
                sel = s;
                break;
            }
        }
    }

    MenuRepeat rep;
    bool redraw = true;
    bn::vector<bn::sprite_ptr, 24> icons;
    bn::optional<bn::sprite_ptr> selector;
    TextSprites ts;

    while(true)
    {
        if(redraw)
        {
            redraw = false;
            icons.clear();
            ts.clear();

            for(int s = 0; s < 3 + BAG_SIZE; ++s)
            {
                const Item& it = *inv_item(s);

                if(it.empty())
                {
                    continue;
                }

                bn::sprite_ptr sp = bn::sprite_items::spr_items.create_sprite(slot_x(s), slot_y(s), item_icon(it));
                sp.set_bg_priority(0);
                sp.set_z_order(2);

                if(mode != INV_NORMAL && ! slot_allowed(s, mode))
                {
                    sp.set_visible((s & 1) == 0 && false);
                }

                icons.push_back(bn::move(sp));
            }

            const char* title = mode == INV_UPGRADE ? "Upgrade which item?" :
                                mode == INV_IDENTIFY ? "Identify which item?" : "Your pack";
            text(ts, -112, -70, title, mode == INV_NORMAL ? TC_YELLOW : TC_CYAN);

            bn::string<16> gold("$");
            gold.append(bn::to_string<8>(g.hero.gold));
            text(ts, 70, -70, gold, TC_YELLOW);

            text(ts, -112, -57, "Wpn   Arm   Ring", TC_GREY);

            const Item& it = *inv_item(sel);

            if(! it.empty())
            {
                int lines = wrapped(ts, 8, -44, item_name(it), 104, (it.flags & IF_CURSED) && (it.flags & IF_KNOWN)
                                    ? TC_RED : TC_WHITE, 2);
                wrapped(ts, 8, -44 + lines * 9 + 2, item_desc(it), 104, TC_GREY, 3);

                if(g.hero.quick == sel - 3 && sel >= 3)
                {
                    text(ts, 8, 6, "(quick slot)", TC_CYAN);
                }
            }
            else
            {
                text(ts, 8, -44, sel < 3 ? "(nothing equipped)" : "(empty)", TC_GREY);
            }

            stats_text(ts, 8, 24);
            text(ts, 8, 60, mode == INV_NORMAL ? "A: act  B: close" : "A: pick  B: cancel", TC_GREY);

            selector = bn::sprite_items::spr_selector.create_sprite(slot_x(sel), slot_y(sel));
            selector->set_bg_priority(0);
            selector->set_z_order(1);
        }

        frame();
        int dx, dy;
        rep.dir(dx, dy);

        if(dx || dy)
        {
            int ns = sel;

            if(sel < 3)
            {
                if(dx) ns = (sel + dx + 3) % 3;
                if(dy > 0) ns = 3 + sel;
                if(dy < 0) ns = 3 + 15 + sel;
            }
            else
            {
                int b = sel - 3, col = b % 5, row = b / 5;

                if(dx)
                {
                    col = (col + dx + 5) % 5;
                    ns = 3 + row * 5 + col;
                }

                if(dy)
                {
                    row += dy;

                    if(row < 0)
                    {
                        ns = col < 3 ? col : 2;
                    }
                    else if(row > 3)
                    {
                        ns = col < 3 ? col : 2;
                    }
                    else
                    {
                        ns = 3 + row * 5 + col;
                    }
                }
            }

            sel = ns;
            redraw = true;
            continue;
        }

        if(bn::keypad::b_pressed() || (mode == INV_NORMAL && bn::keypad::select_pressed()))
        {
            chosen_ref = -1;
            break;
        }

        if(bn::keypad::a_pressed())
        {
            Item& it = *inv_item(sel);

            if(mode != INV_NORMAL)
            {
                if(slot_allowed(sel, mode))
                {
                    chosen_ref = sel;
                    break;
                }

                continue;
            }

            if(it.empty())
            {
                continue;
            }

            const char* labels[6];
            int codes[6];
            int n = action_menu(it, sel < 3, sel, labels, codes);
            ts.clear();
            text(ts, 8, -44, item_name(it), TC_YELLOW);
            int pick = choose(labels, n, 16, 19 - (n + 2) - 1, 13);
            draw_inventory_frame();
            redraw = true;

            if(pick < 0)
            {
                continue;
            }

            int bag = sel - 3;
            int code = codes[pick];
            bool done = true;

            switch(code)
            {
            case 1:
                if(it.kind == IK_SCROLL && (it.sub == SC_UPGRADE || it.sub == SC_IDENTIFY))
                {
                    if(! item_known(it))
                    {
                        bn::string<64> s("It is a Scroll of ");
                        s.append(scroll_names[it.sub]);
                        s.append('!');
                        msg(s, TC_CYAN);
                    }

                    render::hide_world(false);
                    scroll_with_item(bag);
                    result.kind = InvResult::DONE;
                    render::ui_clear();
                    render::ui_reload();
                    render::set_hud_enabled(true);
                    render::hide_world(false);
                    render::refresh_hud();
                    return result;
                }

                hero_use_item(bag);
                break;
            case 2:
                hero_equip(bag);
                break;
            case 3:
                hero_unequip(sel);
                break;
            case 4:
                result.kind = InvResult::THROW;
                result.index = bag;
                break;
            case 5:
                hero_drop_item(bag);
                break;
            case 6:
                g.hero.quick = uint8_t(bag);
                msg("Assigned to the R button.", TC_CYAN);
                done = false;
                break;
            case 7:
                result.kind = InvResult::ZAP;
                result.index = bag;
                break;
            default:
                done = false;
                break;
            }

            if(done)
            {
                if(result.kind == InvResult::NONE)
                {
                    result.kind = InvResult::DONE;
                }

                break;
            }
        }
    }

    icons.clear();
    ts.clear();
    selector.reset();
    render::ui_clear();
    render::ui_reload();
    render::set_hud_enabled(true);
    render::hide_world(false);
    render::refresh_hud();
    return result;
}

// ---------------------------------------------------------------------------
// Targeting and looking
// ---------------------------------------------------------------------------

void visible_monsters(bn::vector<int, MAX_MONS>& out)
{
    out.clear();

    for(int i = 0; i < MAX_MONS; ++i)
    {
        const Monster& m = lvl().mons[i];

        if(m.alive() && world.visible[m.pos])
        {
            out.push_back(i);
        }
    }

    // sort by distance to the hero
    for(int i = 1; i < out.size(); ++i)
    {
        for(int j = i; j > 0; --j)
        {
            auto d = [](int mi) {
                int p = lvl().mons[mi].pos;
                int dx = cx(p) - cx(g.hero.pos), dy = cy(p) - cy(g.hero.pos);
                return dx * dx + dy * dy;
            };

            if(d(out[j]) < d(out[j - 1]))
            {
                int t = out[j]; out[j] = out[j - 1]; out[j - 1] = t;
            }
        }
    }
}

int awake_visible_monsters()
{
    int n = 0;

    for(const Monster& m : lvl().mons)
    {
        if(m.alive() && world.visible[m.pos] && m.state != MS_SLEEP)
        {
            ++n;
        }
    }

    return n;
}

int choose_target(const char* prompt)
{
    bn::vector<int, MAX_MONS> mons;
    visible_monsters(mons);
    int idx = 0;
    int pos;

    if(! mons.empty())
    {
        pos = lvl().mons[mons[0]].pos;
    }
    else
    {
        int x = cx(g.hero.pos) + (g.hero.facing_left ? -3 : 3);
        x = x < 0 ? 0 : x >= W ? W - 1 : x;
        pos = cell(x, cy(g.hero.pos));
    }

    msg(prompt, TC_CYAN);
    MenuRepeat rep;
    int result = -1;

    while(true)
    {
        render::set_cursor(pos);
        frame();
        int dx, dy;
        rep.dir(dx, dy);

        if(dx || dy)
        {
            int nx = cx(pos) + dx, ny = cy(pos) + dy;

            if(inside(nx, ny))
            {
                pos = cell(nx, ny);
            }
        }

        if(! mons.empty() && (bn::keypad::l_pressed() || bn::keypad::r_pressed()))
        {
            idx = (idx + (bn::keypad::r_pressed() ? 1 : mons.size() - 1)) % mons.size();
            pos = lvl().mons[mons[idx]].pos;
        }

        if(bn::keypad::a_pressed())
        {
            if(pos != g.hero.pos)
            {
                result = pos;
                break;
            }
        }

        if(bn::keypad::b_pressed())
        {
            break;
        }
    }

    render::set_cursor(-1);
    return result;
}

void describe_cell(int pos)
{
    render::clear_messages();
    const Level& L = lvl();

    if(! L.is_seen(pos))
    {
        msg("You have not explored there.", TC_GREY);
        return;
    }

    if(pos == g.hero.pos)
    {
        bn::string<64> s("You, a level ");
        s.append(bn::to_string<4>(g.hero.level));
        s.append(' ');
        s.append(class_names[g.hero.cls]);
        s.append('.');
        msg(s);
        return;
    }

    int mi = monster_at(pos);

    if(mi >= 0 && (world.visible[pos] || g.hero.mindsight))
    {
        const Monster& m = L.mons[mi];
        bn::string<64> s(m.info().name);
        s.append(" (");
        s.append(bn::to_string<4>(m.hp));
        s.append('/');
        s.append(bn::to_string<4>(m.max_hp));
        s.append(m.state == MS_SLEEP ? ", asleep)" : m.state == MS_FLEE ? ", fleeing)" :
                 m.state == MS_WANDER ? ", wandering)" : ", hunting)");
        msg(s, TC_RED);
        msg(m.info().desc, TC_GREY);
        return;
    }

    for(const GroundItem& gi : L.items)
    {
        if(gi.item.kind != IK_NONE && gi.pos == pos && world.visible[pos])
        {
            msg(item_name(gi.item), TC_YELLOW);
        }
    }

    static const char* const names[T_COUNT] = {
        "Darkness.", "Floor.", "A solid wall.", "A closed door.", "An open door.", "A solid wall.",
        "Stairs leading down.", "Stairs leading up.", "Liquid.", "Grass.", "Tall grass blocks the view.",
        "Floor.", "A trap. Avoid it.", "A sprung trap.", "A statue.", "Scorched floor.", "A pedestal.",
        "Shelves of old books.", "A locked vault door."
    };

    const char* d = names[L.terrain[pos]];

    if(L.terrain[pos] == T_LIQUID)
    {
        d = zone_of(g.depth) == 3 ? "Molten lava. Deadly." : "Shallow water.";
    }

    msg(d, TC_WHITE);
}

void travel_to(int dest);

void look_mode()
{
    int pos = g.hero.pos;
    MenuRepeat rep;
    render::force_messages(true);
    describe_cell(pos);

    while(true)
    {
        render::set_cursor(pos);
        render::focus_camera(pos);
        frame();
        int dx, dy;
        rep.dir(dx, dy);

        if(dx || dy)
        {
            int nx = cx(pos) + dx, ny = cy(pos) + dy;

            if(inside(nx, ny))
            {
                pos = cell(nx, ny);
                describe_cell(pos);
            }
        }

        if(bn::keypad::a_pressed())
        {
            render::set_cursor(-1);
            render::focus_camera(-1);
            render::force_messages(false);

            if(pos != g.hero.pos && lvl().is_seen(pos))
            {
                travel_to(pos);
            }

            return;
        }

        if(bn::keypad::b_pressed() || bn::keypad::select_pressed())
        {
            break;
        }
    }

    render::set_cursor(-1);
    render::focus_camera(-1);
    render::force_messages(false);
}

void settle()
{
    for(int i = 0; i < 12 && render::animating(); ++i)
    {
        frame();
    }
}

void travel_to(int dest)
{
    // distance field from the destination over explored, passable cells
    static uint16_t dist[N];
    static uint16_t queue[N];

    for(int i = 0; i < N; ++i)
    {
        dist[i] = 0xFFFF;
    }

    const Level& L = lvl();

    auto ok = [&L](int c) {
        int t = L.terrain[c];
        return L.is_seen(c) && passable_for_hero(c) && t != T_TRAP &&
               ! (t == T_LIQUID && zone_of(g.depth) == 3);
    };

    if(! ok(dest) && L.terrain[dest] != T_LOCKED_DOOR)
    {
        msg("You can't get there.", TC_GREY);
        return;
    }

    int head = 0, tail = 0;
    dist[dest] = 0;
    queue[tail++] = uint16_t(dest);

    while(head < tail)
    {
        int c = queue[head++];

        for(int dy = -1; dy <= 1; ++dy)
        {
            for(int dx = -1; dx <= 1; ++dx)
            {
                int nx = cx(c) + dx, ny = cy(c) + dy;

                if((! dx && ! dy) || ! inside(nx, ny))
                {
                    continue;
                }

                int nc = cell(nx, ny);

                if(dist[nc] != 0xFFFF || ! ok(nc))
                {
                    continue;
                }

                if(dx && dy)
                {
                    // same corner rule as the game uses
                    if(! passable_for_hero(cell(cx(c) + dx, cy(c))) || ! passable_for_hero(cell(cx(c), cy(c) + dy)))
                    {
                        continue;
                    }

                    int t1 = L.terrain[c], t2 = L.terrain[nc];

                    if(t1 == T_DOOR || t1 == T_DOOR_OPEN || t2 == T_DOOR || t2 == T_DOOR_OPEN)
                    {
                        continue;
                    }
                }

                dist[nc] = uint16_t(dist[c] + 1);
                queue[tail++] = uint16_t(nc);
            }
        }
    }

    if(dist[g.hero.pos] == 0xFFFF)
    {
        msg("You can't find a way there.", TC_GREY);
        return;
    }

    int start_threat = awake_visible_monsters();
    int start_depth = g.depth;

    for(int steps = 0; steps < 200 && g.hero.pos != dest && ! g.dead; ++steps)
    {
        int best = -1, best_d = dist[g.hero.pos];

        for(int dy = -1; dy <= 1; ++dy)
        {
            for(int dx = -1; dx <= 1; ++dx)
            {
                int nx = cx(g.hero.pos) + dx, ny = cy(g.hero.pos) + dy;

                if((! dx && ! dy) || ! inside(nx, ny))
                {
                    continue;
                }

                int nc = cell(nx, ny);

                if(dist[nc] < best_d && monster_at(nc) < 0)
                {
                    best_d = dist[nc];
                    best = nc;
                }
            }
        }

        if(best < 0)
        {
            break;
        }

        int hp_before = g.hero.hp;

        if(! hero_try_move(cx(best) - cx(g.hero.pos), cy(best) - cy(g.hero.pos), false))
        {
            break;
        }

        settle();

        if(g.depth != start_depth || awake_visible_monsters() > start_threat || g.hero.hp < hp_before ||
           bn::keypad::b_held())
        {
            break;
        }
    }
}

// ---------------------------------------------------------------------------
// Screens
// ---------------------------------------------------------------------------

void show_help()
{
    render::hide_world(true);
    render::set_hud_enabled(false);
    render::ui_panel(0, 0, 30, 20);
    render::ui_reload();
    TextSprites ts;
    text(ts, 0, -66, "Controls", TC_YELLOW, true);
    const char* lines[] = {
        "D-Pad   move / attack",
        "        (two at once: diagonal)",
        "A       pick up, stairs, wait",
        "B       open your pack",
        "L       search  (hold: rest)",
        "R       use quick-slot item",
        "SELECT  look around / travel",
        "START   game menu",
    };
    int y = -48;

    for(const char* l : lines)
    {
        text(ts, -108, y, l, TC_WHITE);
        y += 12;
    }

    text(ts, 0, 66, "Press A", TC_GREY, true);
    wait_for_a();
    ts.clear();
    render::ui_clear();
    render::ui_reload();
}

void show_hero()
{
    render::hide_world(true);
    render::set_hud_enabled(false);
    render::ui_panel(0, 0, 30, 20);
    render::ui_reload();
    TextSprites ts;
    const Hero& h = g.hero;
    bn::string<48> s("Level ");
    s.append(bn::to_string<4>(h.level));
    s.append(' ');
    s.append(class_names[h.cls]);
    text(ts, 0, -66, s, TC_YELLOW, true);

    auto line = [&](int row, const char* label, int a, int b = -99999) {
        bn::string<48> l(label);
        l.append(bn::to_string<8>(a));

        if(b != -99999)
        {
            l.append(" / ");
            l.append(bn::to_string<8>(b));
        }

        text(ts, -100, -44 + row * 11, l, TC_WHITE);
    };

    line(0, "Health   ", h.hp, h.max_hp);
    line(1, "Exp      ", h.xp, xp_needed(h.level));
    line(2, "Strength ", h.str);
    line(3, "Accuracy ", hero_accuracy());
    line(4, "Evasion  ", hero_evasion());
    line(5, "Depth    ", g.depth, g.max_depth);
    line(6, "Gold     ", h.gold);
    line(7, "Kills    ", g.kills);
    line(8, "Turns    ", int(g.turns));
    text(ts, 0, 66, "Press A", TC_GREY, true);
    wait_for_a();
    ts.clear();
    render::ui_clear();
    render::ui_reload();
}

void show_rankings()
{
    render::ui_panel(0, 0, 30, 20);
    render::ui_reload();
    TextSprites ts;
    text(ts, 0, -66, "Hall of Heroes", TC_YELLOW, true);
    save::Rank ranks[save::RANKS];
    int n = save::ranks(ranks);

    if(n == 0)
    {
        text(ts, 0, -10, "No adventurers yet.", TC_GREY, true);
    }

    for(int i = 0; i < n; ++i)
    {
        const save::Rank& r = ranks[i];
        bn::string<48> a(bn::to_string<4>(i + 1));
        a.append(". ");
        a.append(class_names[r.cls % HC_COUNT]);
        a.append(" lv");
        a.append(bn::to_string<4>(r.level));
        a.append("  ");
        a.append(bn::to_string<8>(int(r.score)));
        text(ts, -104, -44 + i * 22, a, r.won ? TC_YELLOW : TC_WHITE);

        bn::string<48> b;

        if(r.won)
        {
            b.append("Won with the Ember Heart");
        }
        else
        {
            b.append("D");
            b.append(bn::to_string<4>(r.depth));
            b.append(": ");
            char cause[25];
            bn::memory::copy(r.cause[0], 24, cause[0]);
            cause[24] = 0;
            b.append(cause);
        }

        text(ts, -92, -44 + i * 22 + 9, b, TC_GREY);
    }

    text(ts, 0, 66, "Press A", TC_GREY, true);
    wait_for_a();
    ts.clear();
    render::ui_clear();
    render::ui_reload();
}

bool pause_menu()
{
    // returns true when the player saved and quit
    render::hide_world(true);
    render::set_hud_enabled(false);
    render::ui_clear();
    render::ui_panel(0, 0, 30, 20);
    render::ui_reload();
    const char* opts[] = { "Resume", "Hero", "Controls", "Save & quit" };

    while(true)
    {
        TextSprites ts;
        text(ts, 0, -60, "Paused", TC_YELLOW, true);
        int pick = choose(opts, 4, 9, 7, 12);
        ts.clear();

        if(pick == 1)
        {
            show_hero();
            render::ui_panel(0, 0, 30, 20);
            render::ui_reload();
            continue;
        }

        if(pick == 2)
        {
            show_help();
            render::ui_panel(0, 0, 30, 20);
            render::ui_reload();
            continue;
        }

        render::ui_clear();
        render::ui_reload();

        if(pick == 3)
        {
            bool ok = save::save_game();
            render::set_hud_enabled(true);
            render::hide_world(false);

            if(! ok)
            {
                msg("Saving failed!", TC_RED);
                return false;
            }

            return true;
        }

        render::set_hud_enabled(true);
        render::hide_world(false);
        render::refresh_hud();
        return false;
    }
}

void end_screen(bool won)
{
    save::erase();
    save::Rank r;
    r.cls = g.hero.cls;
    r.depth = g.depth;
    r.level = g.hero.level;
    r.won = won ? 1 : 0;
    r.score = uint32_t(score());
    bn::memory::clear(24, r.cause[0]);

    for(int i = 0; i < 23 && g.death_cause[i]; ++i)
    {
        r.cause[i] = g.death_cause[i];
    }

    save::add_rank(r);

    render::wait_frames(won ? 30 : 60);
    render::hide_world(true);
    render::set_hud_enabled(false);
    render::ui_panel(2, 3, 26, 14);
    render::ui_reload();
    TextSprites ts;

    if(won)
    {
        text(ts, 0, -48, "VICTORY", TC_ORANGE, true);
        text(ts, 0, -30, "The Ember Heart is yours.", TC_YELLOW, true);
        text(ts, 0, -20, "Its warmth will light the way", TC_WHITE, true);
        text(ts, 0, -10, "back to the surface.", TC_WHITE, true);
    }
    else
    {
        text(ts, 0, -48, "Here lies a brave", TC_GREY, true);
        bn::string<48> s(class_names[g.hero.cls]);
        s.append(", level ");
        s.append(bn::to_string<4>(g.hero.level));
        text(ts, 0, -36, s, TC_WHITE, true);
        bn::string<48> c("Slain by ");
        c.append(g.death_cause);
        text(ts, 0, -20, c, TC_RED, true);
        bn::string<48> d("on depth ");
        d.append(bn::to_string<4>(g.depth));
        text(ts, 0, -10, d, TC_WHITE, true);
    }

    bn::string<48> sc("Gold ");
    sc.append(bn::to_string<8>(g.hero.gold));
    sc.append("   Score ");
    sc.append(bn::to_string<8>(score()));
    text(ts, 0, 8, sc, TC_YELLOW, true);
    text(ts, 0, 30, "Press A", TC_GREY, true);
    wait_for_a();
    ts.clear();
    render::ui_clear();
    render::ui_reload();
    render::clear_messages();
}

// ---------------------------------------------------------------------------
// Title and class selection
// ---------------------------------------------------------------------------

int class_select()
{
    render::ui_panel(0, 0, 30, 20);
    render::ui_reload();

    static const char* const desc[HC_COUNT] = {
        "Tough and well armored. Starts with a short sword and leather vest. Gains extra health as he grows.",
        "Frail but learned. Her Wand of Sparks recharges quickly, and she knows any wand she picks up.",
        "Quiet and quick. Sneak attacks deal double damage and hidden things are easy to find.",
        "A keen eye. Thrown weapons hit harder and rarely break. Knows Potions of Healing.",
    };

    int sel = 0;
    MenuRepeat rep;

    while(true)
    {
        bn::vector<bn::sprite_ptr, 4> heroes;
        TextSprites ts;
        text(ts, 0, -66, "Choose your hero", TC_YELLOW, true);

        for(int i = 0; i < HC_COUNT; ++i)
        {
            bn::sprite_ptr s = bn::sprite_items::spr_heroes.create_sprite(-84 + i * 56, -30, i * 2);
            s.set_bg_priority(0);

            if(i == sel)
            {
                s.set_scale(2);
            }

            heroes.push_back(bn::move(s));
            text(ts, -84 + i * 56, -4, class_names[i], i == sel ? TC_YELLOW : TC_GREY, true);
        }

        wrapped(ts, -104, 14, desc[sel], 208, TC_WHITE, 4);
        text(ts, 0, 66, "A: begin   B: back", TC_GREY, true);

        int anim = 0;

        while(true)
        {
            frame();
            ++anim;
            heroes[sel].set_tiles(bn::sprite_items::spr_heroes.tiles_item(), sel * 2 + (anim / 24) % 2);
            int dx, dy;
            rep.dir(dx, dy);

            if(dx)
            {
                sel = (sel + dx + HC_COUNT) % HC_COUNT;
                break;
            }

            if(bn::keypad::a_pressed())
            {
                render::ui_clear();
                render::ui_reload();
                return sel;
            }

            if(bn::keypad::b_pressed())
            {
                render::ui_clear();
                render::ui_reload();
                return -1;
            }
        }
    }
}

void title_background()
{
    // A fully revealed level drifts slowly behind the title.
    new_game(0, uint32_t(bn::timer().elapsed_ticks()) ^ 0xA5A5u);
    int depth = 1 + rnd(19);

    if(is_boss_depth(depth))
    {
        ++depth;
    }

    generate_level(depth);
    g.depth = uint8_t(depth);
    g.hero.pos = lvl().entrance;

    for(int c = 0; c < N; ++c)
    {
        lvl().set_seen(c);
        world.visible[c] = 1;
    }

    render::set_zone(zone_of(depth));
    render::refresh_map();
}

}  // namespace

void title_screen()
{
    render::release_world();
    render::set_hud_enabled(false);
    render::ui_clear();
    render::ui_reload();
    title_background();
    render::focus_camera(-2);

    while(true)
    {
        bool has_save = save::exists();
        const char* opts[4];
        int codes[4];
        int n = 0;

        if(has_save)
        {
            opts[n] = "Continue"; codes[n++] = 0;
        }

        opts[n] = "New game"; codes[n++] = 1;
        opts[n] = "Hall of Heroes"; codes[n++] = 2;
        opts[n] = "Controls"; codes[n++] = 3;

        TextSprites ts;
        bn::vector<bn::sprite_ptr, 16> logo;
        bn::sprite_text_generator& t = render::text_generator();
        t.set_center_alignment();
        t.set_palette_item(render::palette_for(TC_ORANGE));
        t.generate(0, 0, "EMBERDEEP", logo);
        t.set_palette_item(render::palette_for(TC_WHITE));
        t.set_left_alignment();

        for(bn::sprite_ptr& s : logo)
        {
            s.set_x(s.x() * 2);
            s.set_y(-52);
            s.set_double_size_mode(bn::sprite_double_size_mode::ENABLED);
            s.set_scale(2);
        }

        text(ts, 0, -26, "Descend. Find the Ember Heart.", TC_GREY, true);
        text(ts, 0, 72, "An original roguelike for GBA", TC_GREY, true);

        // menu with a manual camera drift
        render::ui_panel(8, 9, 14, n + 2);
        render::ui_reload();
        int sel = 0;
        MenuRepeat rep;
        int drift = 0;
        int picked = -1;

        while(picked < 0)
        {
            TextSprites ms;

            for(int i = 0; i < n; ++i)
            {
                bn::string<32> s(i == sel ? "> " : "  ");
                s.append(opts[i]);
                text(ms, -54, -80 + (10 + i) * 8 + 4, s, i == sel ? TC_YELLOW : TC_WHITE);
            }

            while(true)
            {
                ++drift;
                int phase = drift % 1600;
                int px = phase < 800 ? phase : 1600 - phase;
                render::camera().set_position(-120 + px * 240 / 800, -60 + (px * 120) / 800);
                frame();
                int dx, dy;
                rep.dir(dx, dy);

                if(dy)
                {
                    sel = (sel + dy + n) % n;
                    break;
                }

                if(bn::keypad::a_pressed() || bn::keypad::start_pressed())
                {
                    picked = codes[sel];
                    break;
                }
            }
        }

        ts.clear();
        logo.clear();
        render::ui_clear();
        render::ui_reload();

        if(picked == 0)
        {
            render::release_world();

            if(save::load_game())
            {
                render::focus_camera(-1);
                render::set_hud_enabled(true);
                resume_level();
                return;
            }

            title_background();
            continue;
        }

        if(picked == 1)
        {
            int cls = class_select();

            if(cls < 0)
            {
                continue;
            }

            render::release_world();
            render::focus_camera(-1);
            render::set_hud_enabled(true);
            render::clear_messages();
            new_game(cls, uint32_t(bn::timer().elapsed_ticks()) * 2654435761u + uint32_t(drift));
            enter_level(1, true);
            msg("Find the Ember Heart, deep below.", TC_YELLOW);
            msg("Press START for help and options.", TC_GREY);
            save::save_game();
            return;
        }

        if(picked == 2)
        {
            show_rankings();
            continue;
        }

        if(picked == 3)
        {
            show_help();
            render::ui_clear();
            render::ui_reload();
            continue;
        }
    }
}

void game_loop()
{
    int dir_wait = 0;
    int acc_dx = 0, acc_dy = 0;
    int repeat_timer = 0;
    bool repeat_blocked = false;
    int last_fail_dx = 0, last_fail_dy = 0, last_fail_timer = 0;
    int l_held_frames = 0;
    bool resting = false;
    int last_threat = awake_visible_monsters();
    int last_depth = g.depth;

    while(true)
    {
        if(g.dead)
        {
            render::refresh_hud();
            end_screen(false);
            return;
        }

        if(g.won)
        {
            {
                const char* v = "Victorious";

                for(int i = 0; i < 11; ++i)
                {
                    g.death_cause[i] = v[i];
                }
            }
            render::refresh_hud();
            end_screen(true);
            return;
        }

        if(g.depth != last_depth)
        {
            last_depth = g.depth;
            last_threat = awake_visible_monsters();
            save::save_game();
        }

        frame();

        if(last_fail_timer)
        {
            --last_fail_timer;
        }

        if(render::animating())
        {
            continue;
        }

        if(g.hero.paralysed)
        {
            hero_wait(false);
            render::wait_frames(6);
            continue;
        }

        int threat = awake_visible_monsters();

        if(threat > last_threat)
        {
            repeat_blocked = true;
            resting = false;
        }

        last_threat = threat;

        // resting
        if(resting)
        {
            if(any_dir_pressed() || bn::keypad::b_pressed() || bn::keypad::a_pressed() || threat > 0 ||
               g.hero.hp >= g.hero.max_hp || g.hero.hunger >= STARVING)
            {
                resting = false;
                msg(g.hero.hp >= g.hero.max_hp ? "You feel rested." : "You stop resting.", TC_GREY);
            }
            else
            {
                hero_wait(true);
                continue;
            }
        }

        // directional movement: a short window lets two directions combine into a diagonal
        if(any_dir_pressed())
        {
            if(dir_wait == 0)
            {
                dir_wait = 3;
                acc_dx = acc_dy = 0;
            }
        }

        if(dir_wait > 0)
        {
            int hx, hy;
            held_dir(hx, hy);

            if(hx)
            {
                acc_dx = hx;
            }

            if(hy)
            {
                acc_dy = hy;
            }

            if(--dir_wait == 0)
            {
                int dx = acc_dx, dy = acc_dy;

                if(dx || dy)
                {
                    bool confirm = last_fail_timer && dx == last_fail_dx && dy == last_fail_dy;
                    int depth = g.depth;

                    if(! hero_try_move(dx, dy, confirm))
                    {
                        last_fail_dx = dx;
                        last_fail_dy = dy;
                        last_fail_timer = 90;
                    }
                    else
                    {
                        last_fail_timer = 0;
                    }

                    (void) depth;
                    repeat_timer = 10;
                    repeat_blocked = false;
                }
            }

            continue;
        }

        if(any_dir_held() && ! repeat_blocked)
        {
            if(--repeat_timer <= 0)
            {
                int dx, dy;
                held_dir(dx, dy);

                if(! hero_try_move(dx, dy, false))
                {
                    repeat_blocked = true;
                }

                repeat_timer = 1;
            }

            continue;
        }

        if(! any_dir_held())
        {
            repeat_blocked = false;
        }

        if(bn::keypad::a_pressed())
        {
            if(! hero_interact())
            {
                hero_wait(false);
            }

            continue;
        }

#ifdef EMB_DEBUG
        if(bn::keypad::select_pressed() && bn::keypad::l_held())
        {
            // debug warp: next depth, full health
            g.hero.hp = g.hero.max_hp;
            g.hero.hunger = 0;

            if(g.depth < MAX_DEPTH)
            {
                enter_level(g.depth + 1, true);
            }

            continue;
        }

        if(bn::keypad::start_pressed() && bn::keypad::l_held())
        {
            // debug: spawn a monster to the right of the hero
            int c = g.hero.pos + 1;

            if(passable_for_hero(c) && monster_at(c) < 0)
            {
                for(Monster& m : lvl().mons)
                {
                    if(! m.alive())
                    {
                        m = make_monster(random_monster_type(g.depth), c, g.depth);
                        m.state = MS_HUNT;
                        break;
                    }
                }
            }

            end_hero_turn(10);
            continue;
        }
#endif

        if(bn::keypad::l_held())
        {
            ++l_held_frames;

            if(l_held_frames == 24)
            {
                resting = true;
                msg("You rest...", TC_GREY);
            }

            continue;
        }

        if(bn::keypad::l_released())
        {
            if(l_held_frames < 24)
            {
                msg("You search carefully.", TC_GREY);
                hero_wait(true);
            }

            l_held_frames = 0;
            continue;
        }

        l_held_frames = 0;

        if(bn::keypad::b_pressed())
        {
            int ref = -1;
            InvResult r = inventory(INV_NORMAL, ref);

            if(r.kind == InvResult::THROW || r.kind == InvResult::ZAP)
            {
                int target = choose_target(r.kind == InvResult::THROW ? "Throw at? (L/R: next target)" :
                                                                       "Zap at? (L/R: next target)");

                if(target >= 0)
                {
                    if(r.kind == InvResult::THROW)
                    {
                        hero_throw_item(r.index, target);
                    }
                    else
                    {
                        hero_zap_wand(r.index, target);
                    }
                }
            }

            continue;
        }

        if(bn::keypad::r_pressed())
        {
            Hero& h = g.hero;

            if(h.quick == 0xFF || h.bag[h.quick].empty())
            {
                msg("Nothing in the quick slot. Set it in your pack.", TC_GREY);
                continue;
            }

            Item& it = h.bag[h.quick];
            bool zap = it.kind == IK_WAND;
            int target = choose_target(zap ? "Zap at? (L/R: next target)" : "Throw at? (L/R: next target)");

            if(target >= 0)
            {
                if(zap)
                {
                    hero_zap_wand(h.quick, target);
                }
                else
                {
                    hero_throw_item(h.quick, target);
                }
            }

            continue;
        }


        if(bn::keypad::select_pressed())
        {
            look_mode();
            continue;
        }

        if(bn::keypad::start_pressed())
        {
            if(pause_menu())
            {
                return;
            }

            continue;
        }
    }
}

}

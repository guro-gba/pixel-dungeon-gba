// Emberdeep - render helpers shared with the UI code.

#ifndef EMB_RENDER_H
#define EMB_RENDER_H

#include "bn_sprite_text_generator.h"
#include "bn_sprite_palette_item.h"
#include "bn_camera_ptr.h"

namespace emb::render
{
    bn::sprite_text_generator& text_generator();
    const bn::sprite_palette_item& palette_for(int colour);
    bn::camera_ptr& camera();

    // UI background (32x32 cells of 8x8, the visible part is 30x20)
    void ui_cell(int x, int y, int tile);
    void ui_reload();
    void ui_panel(int x0, int y0, int w, int h);
    void ui_clear();

    void set_hud_enabled(bool enabled);
    void force_messages(bool force);
    void clear_messages();
    void release_world();
}

#endif

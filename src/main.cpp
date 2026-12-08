// Emberdeep - an original roguelike for the Game Boy Advance.

#include "bn_core.h"
#include "emb.h"

int main()
{
    bn::core::init();
    emb::render::init();
    emb::save::init();

    while(true)
    {
        emb::ui::title_screen();
        emb::ui::game_loop();
    }
}

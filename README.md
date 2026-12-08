# Emberdeep

An original turn-based roguelike for the Game Boy Advance, written in C++ with
[Butano](https://github.com/GValiente/butano).

Descend twenty randomly generated floors, survive four themed zones and their
guardians, and claim the **Ember Heart** from the bottom of the dungeon.

![Title](docs/title.png) ![Class select](docs/class.png)
![Combat](docs/combat.png) ![Pack](docs/pack.png)

A ready-to-play ROM is in [`dist/emberdeep.gba`](dist/emberdeep.gba). It saves to
battery SRAM, so it works in mGBA and other emulators, and on flash carts.

## Features

- **20 floors in 4 zones:** the Cellars, the Mines, the Crypt and the Magma Halls.
  Each zone has its own tileset, three regular monsters and a boss on every
  fifth floor.
- **Procedural levels:** rooms joined by corridors, with doors, hidden doors,
  hidden traps, water, lava, grass, statues, libraries, gardens, hidden rooms
  and locked vaults whose key is somewhere else on the floor.
- **Fog of war:** line of sight from shadowcasting. Explored areas are
  remembered and drawn dimmed.
- **Four hero classes:** Knight, Mage, Rogue and Ranger, each with its own
  starting kit and perks.
- **Items:** 7 weapons, 4 armors, 8 potions, 8 scrolls, 5 wands, 4 rings,
  food, darts, throwing knives and vault keys. Potions, scrolls, wands and rings
  start unidentified, with their colours, runes and woods shuffled each run.
  Weapons, armor and rings can be cursed, and upgrade scrolls improve them.
- **Hunger, regeneration and status effects:** poison, burning, paralysis,
  haste, invisibility and mindsight. Fire spreads through grass and doors, and
  gas clouds drift and fade.
- **Monster AI:** monsters sleep, wander, hunt and flee. Some have special
  abilities: slimes split when hit, bats drain blood, goblins steal gold,
  spiders poison, cultists shoot bolts, imps blink, and bosses summon minions.
- **Save and continue:** the game saves when you change floors and from the
  pause menu. Death is permanent, and a Hall of Heroes keeps the top five runs.

## Controls

| Button | Action |
| --- | --- |
| D-Pad | Move or attack. Press two directions together to move diagonally. Hold to keep walking. |
| A | Pick up an item, take the stairs, or wait a turn. |
| B | Open your pack. |
| L | Search nearby for secrets. Hold to rest. |
| R | Use the quick-slot item (a wand or thrown weapon). |
| SELECT | Look around. Press A on an explored cell to walk there. |
| START | Pause menu: hero stats, controls, and save & quit. |

While aiming, L and R cycle through visible enemies, the D-pad moves the cursor
freely, A fires and B cancels.

## Building

1. Install the [Wonderful Toolchain](https://wonderful.asie.pl/) with the GBA
   target and the BlocksDS tools (Butano uses its `grit` and `mmutil`):

   ```sh
   wf-pacman -S target-gba
   wf-config repo enable blocksds
   wf-pacman -Syu
   wf-pacman -S blocksds-toolchain
   export WONDERFUL_TOOLCHAIN=/opt/wonderful
   ```

   devkitARM also works, as long as `DEVKITARM` is set.

2. Fetch Butano (pinned as a submodule) and build:

   ```sh
   git submodule update --init
   make -j8
   ```

   This produces `emberdeep.gba`.

3. Optional: build a debug ROM with cheat keys. L+SELECT warps down one floor,
   and L+START spawns a monster next to you:

   ```sh
   make -j8 EXTRAFLAGS=-DEMB_DEBUG BUILD=build_dbg TARGET=emberdeep_dbg
   ```

### Graphics

Every sprite and tile is original and drawn in code by
[`tools/make_assets.py`](tools/make_assets.py). The hand-made pixel grids are
for heroes, monsters and items, and the dungeon tiles are generated from shapes
and noise. To regenerate `graphics/` after editing the art, run this (requires
Pillow):

```sh
python3 tools/make_assets.py --preview preview.png
```

## Source layout

| File | Contents |
| --- | --- |
| `src/emb_game.cpp` | Turns, combat, monster AI, items, traps, fire, gas and field of view |
| `src/emb_level_gen.cpp` | Room-and-corridor generator, special rooms, monster and item placement |
| `src/emb_render.cpp` | Tile map, sprites, animation, HUD and message log |
| `src/emb_ui.cpp` | Title, class select, pack, targeting, look/travel and menus |
| `src/emb_save.cpp` | Compressed SRAM saves and the Hall of Heroes |
| `src/emb_data.cpp` | Monster, weapon, armor and item tables |

## Third-party code

- [Butano](https://github.com/GValiente/butano), included as a git submodule,
  is under the zlib license. The 8×8 font in
  `graphics/common_variable_8x8_font.*` and
  `include/common_variable_8x8_sprite_font.h` comes from Butano's `common`
  folder. See [`licenses/butano-zlib.txt`](licenses/butano-zlib.txt).

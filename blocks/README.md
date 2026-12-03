# Blocks

A small block-building game for the fx-CG100, in the spirit of Minecraft: dig, collect, build.
Side-on 2D view, 128 x 64 world with grass, dirt, stone, coal, sand, trees and caves.

Put this folder next to `lib/` in the CG100 SDK, then:

    ./build.sh blocks          # -> blocks/Blocks.g3a

## Controls

| Key | Action |
|---|---|
| LEFT / RIGHT | walk |
| UP | jump |
| 4 / 6 / 8 / 2 | move the cursor (up to 4 blocks from you); 5 resets it |
| EXE | mine the block under the cursor |
| OK | place the selected block |
| ALPHA / SHIFT | next / previous block in the hotbar |
| X,theta,T key | craft: 1 wood -> 4 planks |
| BACK | menu: resume, save and quit, quit without saving |

Saves go to `BLOCKS.SAV` in the calculator's storage.

## Files

    src/world.c   world, terrain, physics, mining/placing (no calculator calls; tested on a PC)
    src/main.c    drawing, keys, menus, saving (on lib/cg.h)

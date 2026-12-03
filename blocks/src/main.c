/* Blocks: a small block-building game for the fx-CG100, in the spirit of
   Minecraft: dig, collect, build. Side-on 2D view, a 128 x 64 world.

   Game rules live in world.c (testable on a PC); this file is drawing, keys
   and menus on the shared base (../../lib/cg.h). */

#include "cg.h"
#include "world.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SAVE_FILE "BLOCKS.SAV"
#define REACH     4            /* how far the cursor may go from the player, in tiles */
#define HINT_MS   6000

/* Blocks you can carry and place, in hotbar order. */
static int const hotbar[] = { B_DIRT, B_STONE, B_WOOD, B_PLANKS, B_LEAVES, B_SAND };
#define NSLOTS ((int)(sizeof hotbar / sizeof hotbar[0]))

#define SKY C_RGB(15, 24, 31)

//--- Drawing ------------------------------------------------------------------

static int block_color(int b)
{
    switch(b) {
    case B_GRASS:   return C_RGB(18, 11, 5);
    case B_DIRT:    return C_RGB(18, 11, 5);
    case B_STONE:   return C_RGB(14, 14, 14);
    case B_WOOD:    return C_RGB(14, 9, 4);
    case B_LEAVES:  return C_RGB(5, 16, 4);
    case B_PLANKS:  return C_RGB(24, 18, 9);
    case B_SAND:    return C_RGB(29, 27, 16);
    case B_COAL:    return C_RGB(14, 14, 14);
    case B_BEDROCK: return C_RGB(4, 4, 4);
    default:        return SKY;
    }
}

/* One block with its top-left corner at (sx, sy) on screen. (tx, ty) only
   vary the speckles so the world doesn't look tiled. */
static void draw_block(int sx, int sy, int b, int tx, int ty)
{
    int x2 = sx + TS - 1, y2 = sy + TS - 1;
    drect(sx, sy, x2, y2, block_color(b));
    int speck = ((tx * 7 + ty * 13) & 3) == 0;
    switch(b) {
    case B_GRASS:
        drect(sx, sy, x2, sy + 3, C_RGB(8, 22, 5));
        break;
    case B_DIRT:
        if(speck) drect(sx + 3, sy + 4, sx + 4, sy + 5, C_RGB(13, 8, 3));
        break;
    case B_STONE:
        if(speck) drect(sx + 4, sy + 3, sx + 6, sy + 5, C_RGB(10, 10, 10));
        break;
    case B_COAL:
        drect(sx + 2, sy + 2, sx + 4, sy + 4, C_RGB(2, 2, 2));
        drect(sx + 7, sy + 5, sx + 9, sy + 7, C_RGB(2, 2, 2));
        drect(sx + 3, sy + 8, sx + 5, sy + 10, C_RGB(2, 2, 2));
        break;
    case B_WOOD:
        drect(sx + 3, sy, sx + 4, y2, C_RGB(10, 6, 2));
        drect(sx + 8, sy, sx + 8, y2, C_RGB(18, 12, 6));
        break;
    case B_LEAVES:
        drect(sx + 2, sy + 2, sx + 3, sy + 3, C_RGB(3, 11, 3));
        drect(sx + 7, sy + 6, sx + 8, sy + 7, C_RGB(3, 11, 3));
        drect(sx + 4, sy + 9, sx + 5, sy + 10, C_RGB(3, 11, 3));
        break;
    case B_PLANKS:
        dline(sx, sy + 5, x2, sy + 5, C_RGB(17, 12, 5));
        dline(sx, y2, x2, y2, C_RGB(17, 12, 5));
        break;
    case B_SAND:
        if(speck) drect(sx + 5, sy + 5, sx + 6, sy + 6, C_RGB(25, 23, 12));
        break;
    default:
        break;
    }
}

static void draw_world(world_t const *w, int cam_x, int cam_y)
{
    dclear(SKY);
    int tx0 = cam_x / TS, tx1 = (cam_x + DWIDTH - 1) / TS;
    int ty0 = cam_y / TS, ty1 = (cam_y + DHEIGHT - 1) / TS;
    for(int ty = ty0; ty <= ty1 && ty < WH; ty++)
        for(int tx = tx0; tx <= tx1 && tx < WW; tx++) {
            int b = w->tile[ty * WW + tx];
            if(b != B_AIR)
                draw_block(tx * TS - cam_x, ty * TS - cam_y, b, tx, ty);
        }
}

static void draw_player(world_t const *w, int cam_x, int cam_y)
{
    int sx = (w->x >> 4) - cam_x, sy = (w->y >> 4) - cam_y;
    drect(sx, sy + 8, sx + PW - 1, sy + PH - 1, C_RGB(3, 12, 28));        /* body */
    drect(sx, sy, sx + PW - 1, sy + 7, C_RGB(26, 20, 15));               /* head */
    drect(sx, sy, sx + PW - 1, sy + 1, C_RGB(9, 5, 2));                  /* hair */
    drect(sx + 2, sy + 4, sx + 2, sy + 4, C_BLACK);                      /* eyes */
    drect(sx + 5, sy + 4, sx + 5, sy + 4, C_BLACK);
}

static void draw_cursor(int sx, int sy)
{
    int x2 = sx + TS - 1, y2 = sy + TS - 1;
    dline(sx, sy, x2, sy, C_WHITE);   dline(sx, y2, x2, y2, C_WHITE);
    dline(sx, sy, sx, y2, C_WHITE);   dline(x2, sy, x2, y2, C_WHITE);
    dline(sx + 1, sy + 1, x2 - 1, sy + 1, CG_ACCENT);
    dline(sx + 1, y2 - 1, x2 - 1, y2 - 1, CG_ACCENT);
    dline(sx + 1, sy + 1, sx + 1, y2 - 1, CG_ACCENT);
    dline(x2 - 1, sy + 1, x2 - 1, y2 - 1, CG_ACCENT);
}

static void draw_hud(world_t const *w, int slot)
{
    for(int i = 0; i < NSLOTS; i++) {
        int x = 4 + i * 26, y = 4;
        drect(x, y, x + 23, y + 23, i == slot ? CG_ACCENT : CG_BAR);
        drect(x + 2, y + 2, x + 21, y + 21, C_RGB(6, 7, 9));
        draw_block(x + 6, y + 3, hotbar[i], 0, 0);
        text_right(x + 22, y + 11, C_WHITE, &font_s, "%d", w->count[hotbar[i]]);
    }
    text_right(DWIDTH - 4, 4, C_BLACK, &font_s, "Coal %d", w->count[B_COAL]);
}

//--- Saving -------------------------------------------------------------------

static bool load_game(world_t *w)
{
    int n = save_read(SAVE_FILE, w, (int)sizeof *w);
    return n == (int)sizeof *w && world_valid(w);
}

/* Returns true if saved. */
static bool save_game(world_t const *w)
{
    return save_write(SAVE_FILE, w, (int)sizeof *w) == 0;
}

//--- Main ---------------------------------------------------------------------

int main(void)
{
    if(!cg_init())
        return 1;

    world_t *w = malloc(sizeof *w);
    if(!w) {
        ui_message("Blocks", "Not enough memory.");
        cg_quit();
        return 1;
    }

    bool loaded = false;
    bool tried_load = file_size(SAVE_FILE) > 0 &&
        ui_confirm("Blocks", "Continue your saved world?\n\nOK = continue, BACK = new world");
    if(tried_load)
        loaded = load_game(w);
    if(!loaded) {
        if(tried_load)
            ui_message("Blocks", "That save could not be read. Starting a new world.");
        /* The seed comes from how long the player takes to read the controls. */
        char help[256];
        snprintf(help, sizeof help,
            "Arrows: walk, UP jumps\n4 6 8 2: move the cursor\nEXE: mine     OK: place\n"
            "ALPHA / SHIFT: choose block\n%s: 1 wood -> 4 planks\nBACK: menu",
            key_name(K_XTT));
        ui_message("Blocks", help);
        world_generate(w, (cg_ms() * 2654435761u) ^ 0x0b10c5u);
    }

    int slot = 0, cx = 1, cy = 0;
    uint32_t start = cg_ms();
    bool quit = false;

    while(!quit) {
        keys_update();

        if(key_pressed(K_BACK)) {
            static char const *const items[] = { "Resume", "Save and quit", "Quit without saving" };
            int pick = ui_menu("Blocks", items, 3, 0);
            if(pick == 1) {
                if(!save_game(w))
                    ui_message("Blocks", "Saving failed. Your world was not saved.");
                quit = true;
            }
            else if(pick == 2)
                quit = ui_confirm("Blocks", "Throw away this world?");
            key_wait_release();
            continue;
        }

        int walk = (key_down(K_RIGHT) ? 1 : 0) - (key_down(K_LEFT) ? 1 : 0);
        player_step(w, walk, key_down(K_UP));

        /* Cursor: offset from the player's tile. */
        if(key_repeat(K_4) && cx > -REACH) cx--;
        if(key_repeat(K_6) && cx <  REACH) cx++;
        if(key_repeat(K_8) && cy > -REACH) cy--;
        if(key_repeat(K_2) && cy <  REACH) cy++;
        if(key_pressed(K_5)) { cx = 1; cy = 0; }

        if(key_pressed(K_ALPHA)) slot = (slot + 1) % NSLOTS;
        if(key_pressed(K_SHIFT)) slot = (slot + NSLOTS - 1) % NSLOTS;
        if(key_pressed(K_XTT))   world_craft_planks(w);

        int tx = player_tx(w) + cx, ty = player_ty(w) + cy;
        if(key_repeat(K_EXE)) world_mine(w, tx, ty);
        if(key_repeat(K_OK))  world_place(w, tx, ty, hotbar[slot]);

        /* Camera follows the player, clamped to the world. */
        int cam_x = (w->x >> 4) + PW / 2 - DWIDTH / 2;
        int cam_y = (w->y >> 4) + PH / 2 - DHEIGHT / 2;
        if(cam_x < 0) cam_x = 0;
        if(cam_x > WW * TS - DWIDTH) cam_x = WW * TS - DWIDTH;
        if(cam_y < 0) cam_y = 0;
        if(cam_y > WH * TS - DHEIGHT) cam_y = WH * TS - DHEIGHT;

        draw_world(w, cam_x, cam_y);
        draw_player(w, cam_x, cam_y);
        draw_cursor(tx * TS - cam_x, ty * TS - cam_y);
        draw_hud(w, slot);
        if(cg_ms() - start < HINT_MS)
            ui_hint("EXE mine   OK place   4/6/8/2 aim   BACK menu");
        dupdate();
        cg_sleep_ms(16);
    }

    free(w);
    cg_quit();
    return 0;
}

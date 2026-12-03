/* Blocks: world model. See world.h. */
#include "world.h"

#include <string.h>

/* Tuning, in 1/16 px per frame (and per frame squared). A jump of 76 with
   gravity 10 rises 18 px: one block (12 px) with some room to spare. */
#define WALK     28
#define JUMP     76
#define GRAVITY  10
#define MAXFALL  160
#define STACK    99

uint32_t world_rand(uint32_t *state)
{
    uint32_t x = *state ? *state : 0x9e3779b9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

/* Floor division by TS (tile of a pixel coordinate, also when negative). */
static int tile_of(int px)
{
    return px >= 0 ? px / TS : -1 - ((-px - 1) / TS);
}

int world_get(world_t const *w, int tx, int ty)
{
    if(tx < 0 || tx >= WW || ty >= WH)
        return B_BEDROCK;
    if(ty < 0)
        return B_AIR;
    return w->tile[ty * WW + tx];
}

bool world_solid(world_t const *w, int tx, int ty)
{
    return world_get(w, tx, ty) != B_AIR;
}

static void put(world_t *w, int tx, int ty, int b)
{
    if(tx >= 0 && tx < WW && ty >= 0 && ty < WH)
        w->tile[ty * WW + tx] = (uint8_t)b;
}

//--- Generation ---------------------------------------------------------------

static void make_tree(world_t *w, int x, int ground, uint32_t *rs)
{
    int trunk = 3 + (int)(world_rand(rs) % 3);   /* 3..5 blocks of wood */
    int top = ground - trunk;                    /* y of the highest wood */
    for(int y = top; y < ground; y++)
        put(w, x, y, B_WOOD);
    for(int ly = top - 2; ly <= top; ly++) {
        int r = (ly == top - 2) ? 1 : 2;
        for(int lx = x - r; lx <= x + r; lx++)
            if(world_get(w, lx, ly) == B_AIR)
                put(w, lx, ly, B_LEAVES);
    }
}

void world_generate(world_t *w, uint32_t seed)
{
    memset(w, 0, sizeof *w);
    w->magic = WORLD_MAGIC;
    w->seed = seed;
    uint32_t rs = seed ? seed : 1;

    /* Surface height: a random walk, never more than 1 block per column, so
       every slope can be walked or jumped. */
    int height[WW];
    int h = 26;
    for(int x = 0; x < WW; x++) {
        uint32_t r = world_rand(&rs) % 6;
        if(r == 0 && h > 16) h--;
        else if(r == 1 && h < 36) h++;
        height[x] = h;
    }

    for(int x = 0; x < WW; x++) {
        int sh = height[x];
        for(int y = sh; y < WH; y++) {
            int b;
            if(y == WH - 1)                   b = B_BEDROCK;
            else if(y == sh)                  b = (sh >= 33) ? B_SAND : B_GRASS;
            else if(y <= sh + 4)              b = B_DIRT;
            else if(y > sh + 6 && world_rand(&rs) % 32 == 0) b = B_COAL;
            else                              b = B_STONE;
            put(w, x, y, b);
        }
    }

    /* Caves: short random tunnels. Never touch bedrock. */
    for(int worm = 0; worm < 24; worm++) {
        int cx = (int)(world_rand(&rs) % WW);
        int cy = 34 + (int)(world_rand(&rs) % (WH - 40));
        for(int step = 0; step < 80; step++) {
            static const int8_t dxy[5][2] = {{0,0},{1,0},{-1,0},{0,1},{0,-1}};
            for(int k = 0; k < 5; k++) {
                int tx = cx + dxy[k][0], ty = cy + dxy[k][1];
                int b = world_get(w, tx, ty);
                if(b == B_STONE || b == B_DIRT || b == B_COAL)
                    put(w, tx, ty, B_AIR);
            }
            cx += (int)(world_rand(&rs) % 3) - 1;
            if(world_rand(&rs) % 5 == 0)
                cy += (int)(world_rand(&rs) % 3) - 1;
            if(cx < 1) cx = 1;
            if(cx > WW - 2) cx = WW - 2;
            if(cy < 30) cy = 30;
            if(cy > WH - 3) cy = WH - 3;
        }
    }

    /* Trees on grass, at least 4 columns apart. */
    int last = -10;
    for(int x = 3; x < WW - 3; x++) {
        if(x - last >= 4 && world_get(w, x, height[x]) == B_GRASS
           && world_rand(&rs) % 6 == 0) {
            make_tree(w, x, height[x], &rs);
            last = x;
        }
    }

    /* Spawn in the middle, with clear sky around. */
    int sx = WW / 2;
    for(int x = sx - 1; x <= sx + 1; x++)
        for(int y = height[sx] - 8; y < height[sx]; y++)
            put(w, x, y, B_AIR);
    w->x = (sx * TS + (TS - PW) / 2) * SUB;
    w->y = (height[sx] * TS - PH) * SUB;
}

//--- Physics ------------------------------------------------------------------

/* Does the hitbox, with its top-left corner at (x16, y16) in 1/16 px, overlap
   a solid tile? */
static bool box_hits(world_t const *w, int x16, int y16)
{
    int left = x16 >> 4, top = y16 >> 4;     /* arithmetic shift = floor */
    int tx0 = tile_of(left), tx1 = tile_of(left + PW - 1);
    int ty0 = tile_of(top),  ty1 = tile_of(top + PH - 1);
    for(int ty = ty0; ty <= ty1; ty++)
        for(int tx = tx0; tx <= tx1; tx++)
            if(world_solid(w, tx, ty))
                return true;
    return false;
}

/* Move along one axis by d (1/16 px), coarse steps first, then single steps
   up to the wall. Returns true if something was hit. */
static bool move_axis(world_t *w, int d, bool horizontal)
{
    int *pos = horizontal ? &w->x : &w->y;
    while(d != 0) {
        int s = d > 0 ? 1 : -1;
        int chunk = (d > 4 || d < -4) ? 4 * s : d;
        int nx = horizontal ? w->x + chunk : w->x;
        int ny = horizontal ? w->y : w->y + chunk;
        if(!box_hits(w, nx, ny)) {
            *pos += chunk;
            d -= chunk;
            continue;
        }
        /* Blocked: creep up to the wall one unit at a time. */
        while(!box_hits(w, horizontal ? w->x + s : w->x,
                           horizontal ? w->y : w->y + s))
            *pos += s;
        return true;
    }
    return false;
}

bool player_on_ground(world_t const *w)
{
    return box_hits(w, w->x, w->y + 1);
}

void player_step(world_t *w, int walk, bool jump)
{
    w->vx = walk * WALK;
    if(jump && player_on_ground(w))
        w->vy = -JUMP;
    w->vy += GRAVITY;
    if(w->vy > MAXFALL)
        w->vy = MAXFALL;

    if(move_axis(w, w->vx, true))
        w->vx = 0;
    if(move_axis(w, w->vy, false))
        w->vy = 0;
}

int player_tx(world_t const *w) { return tile_of((w->x >> 4) + PW / 2); }
int player_ty(world_t const *w) { return tile_of((w->y >> 4) + PH / 2); }

bool world_valid(world_t const *w)
{
    if(w->magic != WORLD_MAGIC)
        return false;
    for(int i = 0; i < WW * WH; i++)
        if(w->tile[i] >= B_COUNT)
            return false;
    for(int b = 0; b < B_COUNT; b++)
        if(w->count[b] < 0 || w->count[b] > STACK)
            return false;
    int px = w->x >> 4, py = w->y >> 4;
    if(px < 0 || px + PW > WW * TS || py < 0 || py + PH > WH * TS)
        return false;
    return !box_hits(w, w->x, w->y);
}

//--- Blocks -------------------------------------------------------------------

bool world_mine(world_t *w, int tx, int ty)
{
    if(tx < 0 || tx >= WW || ty < 0 || ty >= WH)
        return false;
    int b = world_get(w, tx, ty);
    if(b == B_AIR || b == B_BEDROCK)
        return false;
    int item = (b == B_GRASS) ? B_DIRT : b;       /* grass drops dirt */
    if(w->count[item] < STACK)
        w->count[item]++;
    put(w, tx, ty, B_AIR);
    return true;
}

static bool placeable(int b)
{
    return b == B_DIRT || b == B_STONE || b == B_WOOD || b == B_LEAVES
        || b == B_PLANKS || b == B_SAND;
}

bool world_place(world_t *w, int tx, int ty, int block)
{
    if(tx < 0 || tx >= WW || ty < 0 || ty >= WH || !placeable(block))
        return false;
    if(world_get(w, tx, ty) != B_AIR || w->count[block] <= 0)
        return false;

    /* Not inside the player. */
    int left = w->x >> 4, top = w->y >> 4;
    if(tx * TS < left + PW && (tx + 1) * TS > left &&
       ty * TS < top + PH && (ty + 1) * TS > top)
        return false;

    /* Must touch a solid neighbour (no blocks hanging in mid-air). */
    if(!(world_solid(w, tx - 1, ty) || world_solid(w, tx + 1, ty) ||
         world_solid(w, tx, ty - 1) || world_solid(w, tx, ty + 1)))
        return false;

    put(w, tx, ty, block);
    w->count[block]--;
    return true;
}

bool world_craft_planks(world_t *w)
{
    if(w->count[B_WOOD] < 1 || w->count[B_PLANKS] > STACK - 4)
        return false;
    w->count[B_WOOD]--;
    w->count[B_PLANKS] += 4;
    return true;
}

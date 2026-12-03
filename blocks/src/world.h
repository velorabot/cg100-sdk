/* Blocks: world model, terrain generation, physics, mining and placing.
   Pure logic: no drawing, no keys, no calculator calls, so it also compiles
   and runs on a PC for testing. Integers only (no FPU needed). */
#ifndef WORLD_H
#define WORLD_H

#include <stdbool.h>
#include <stdint.h>

#define WW 128              /* world width, tiles */
#define WH 64               /* world height, tiles (y = 0 is the sky) */
#define TS 12               /* tile size, pixels */

/* The player's position and speed are in 1/16 pixel. The hitbox is PW x PH px. */
#define SUB 16
#define PW  8
#define PH  22

enum {
    B_AIR, B_GRASS, B_DIRT, B_STONE, B_WOOD, B_LEAVES, B_PLANKS, B_SAND,
    B_COAL, B_BEDROCK, B_COUNT
};

/* Everything that gets saved. Ints first so every field stays aligned. */
typedef struct {
    int32_t magic;              /* WORLD_MAGIC: bumps when the layout changes */
    int32_t x, y;               /* top-left of the hitbox, 1/16 px */
    int32_t vx, vy;             /* 1/16 px per frame */
    int32_t count[B_COUNT];     /* blocks carried */
    uint32_t seed;
    uint8_t tile[WW * WH];      /* tile[y * WW + x] */
} world_t;

#define WORLD_MAGIC 0x424c4b31   /* "BLK1" */

/* Fresh world from a seed; the player stands on the surface in the middle. */
void world_generate(world_t *w, uint32_t seed);

/* Block at a tile; outside the world: bedrock at the sides and bottom,
   air above the top. */
int  world_get(world_t const *w, int tx, int ty);
/* Is that tile solid (blocks the player)? */
bool world_solid(world_t const *w, int tx, int ty);

/* One physics step. left/right: -1, 0 or +1 walking input. jump: jump if standing. */
void player_step(world_t *w, int walk, bool jump);
bool player_on_ground(world_t const *w);
/* Player's tile (the one under the middle of the body). */
int  player_tx(world_t const *w);
int  player_ty(world_t const *w);

/* Mine the block at a tile into the inventory. False if nothing happened. */
bool world_mine(world_t *w, int tx, int ty);
/* Place a block from the inventory at a tile. Refuses: occupied tile, none
   left, too far from solid ground/blocks to attach to, or inside the player. */
bool world_place(world_t *w, int tx, int ty, int block);
/* Turn 1 wood into 4 planks. */
bool world_craft_planks(world_t *w);

/* Is this (for example freshly loaded) world sane: right magic, known tile
   kinds, sensible counts, player inside the world and not stuck in a block? */
bool world_valid(world_t const *w);

/* Simple deterministic random numbers (also used by the generator). */
uint32_t world_rand(uint32_t *state);

#endif

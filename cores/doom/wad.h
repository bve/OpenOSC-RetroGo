#pragma once
#include "adapter.h"
#include "dmcdat.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

// The host reserves the snapshot buffer for saves. Keep level records
// contiguous in the module and cache WAD pages in both free regions.
#define LEVEL_CAPACITY (170u * 1024u)
extern uint8_t level_memory[LEVEL_CAPACITY];
const dmc_plan_t *level_plan(unsigned map, unsigned skill);
void wad_cache_limit(unsigned level_bytes);
typedef struct { uint32_t offset, size; } Lump;
void wad_open_directory(void);
Lump wad_lump(unsigned id);
void wad_read(uint32_t pos, void *out, uint32_t size);
void wad_wall(int tex, unsigned x, unsigned level, uint8_t *out);
void wad_posts(int masked, int id, unsigned x, uint8_t *out);
void wad_flat(int flat, uint8_t *out);

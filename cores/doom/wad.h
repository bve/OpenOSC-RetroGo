#pragma once
#include "adapter.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

extern uint8_t *level_memory;
void wad_cache_limit(unsigned level_bytes);
void wad_read(uint32_t pos, void *out, uint32_t size);
void wad_wall(int tex, unsigned x, unsigned level, uint8_t *out);
void wad_posts(int masked, int id, unsigned x, uint8_t *out);
void wad_flat(int flat, uint8_t *out);

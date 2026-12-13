#pragma once
#include "retrogo/core.h"

// Capacity of the largest DMC100 level plan.
#define RG_ARENA_BYTES 14800

enum RgResult rg_open(const RgHost *services, uint32_t size);
enum RgResult rg_run(uint32_t buttons, const uint16_t **pixels);

_Noreturn void rg_fail(enum RgResult error);
enum RgResult mount_wad(const RgHost *services, uint32_t size);
void doom_buttons(uint32_t buttons);
const uint16_t *doom_frame(void);

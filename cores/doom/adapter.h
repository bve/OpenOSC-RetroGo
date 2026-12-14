#pragma once
#include "retrogo/core.h"

// Capacity of the largest DMC100 level plan.
#define RG_ARENA_BYTES 14800

enum RgResult rg_open(const RgHost *services, uint32_t size);
enum RgResult rg_run(uint32_t buttons, const uint16_t **pixels);
uint32_t rg_save(enum RgSaveKind kind, void *out, uint32_t capacity);
enum RgResult rg_load(enum RgSaveKind kind, const void *data, uint32_t size);

_Noreturn void rg_fail(enum RgResult error);
enum RgResult mount_wad(const RgHost *services, uint32_t size);

uint32_t doom_save(void *out, uint32_t capacity);
unsigned doom_globals_size(void);
void doom_save_globals(void *dst);
void doom_load_globals(const void *src);
enum RgResult doom_restore(const void *data, uint32_t size);
void doom_reset_buttons(void);
void doom_buttons(uint32_t buttons);
const uint16_t *doom_frame(void);

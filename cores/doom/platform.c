#include "adapter.h"
#include "doomdef.h"
#include "doomstat.h"
#include "fe.h"
#include "i_sound.h"
#include "ovl.h"
#include "dmc_fw.h"
#include "z_zone.h"

// Front-end code stays resident. No overlays or executable data in the WAD.
int dmc_render = 1;
dmc_set_t dmc_set;
ticscratch_t dmc_tic;
_Alignas(8) byte rg_arena[RG_ARENA_BYTES];
const uint16_t ovl_win[OVL_IDS];
int ovl_resident(void) { return 0; }
void ovl_invalidate(void) {}
ovl_fn ovl_entry(int id, int index)
{
#define TABLE(name) case OVL_##name: { \
    extern const ovl_fn ovl_tab_##name[]; \
    extern const uint16_t ovl_cnt_##name; \
    if ((unsigned)index >= ovl_cnt_##name) rg_fail(RG_BAD_ROM); \
    return ovl_tab_##name[index]; }
    switch (id) {
        TABLE(MENU)
        TABLE(WI)
        TABLE(FINALE)
        default: rg_fail(RG_UNSUPPORTED_ROM);
    }
#undef TABLE
}

int ext_read(int file, uint32_t off, void *dst, uint32_t n) { return -1; }
int G_SaveUsable(void) { return SAVE_ENOFILE; }
int G_SaveCheck(int slot, dmc_save_hdr_t *h) { return SAVE_ENOFILE; }
int G_SaveHeader(int slot, dmc_save_hdr_t *h) { return SAVE_ENOFILE; }
int settings_save(const void *src, uint32_t size, uint16_t version) { return 0; }
void snd_volume(int vol) {}
void I_InitSound(boolean prefix) {}
void I_UpdateSound(void) {}
int I_StartSound(sfxinfo_t *s, int channel, int volume, int sep) { return -1; }
void I_StopSound(int handle) {}
boolean I_SoundIsPlaying(int handle) { return false; }
void I_UpdateSoundParams(int handle, int volume, int sep) {}

// The only allocation in this build is the sound channel table.
void Z_Init(void) {}
void Z_FreeTags(int low, int high) {}
void Z_CheckHeap(void) {}
void *Z_Malloc(int bytes, int tag, void *user)
{
    static _Alignas(8) byte pool[256];
    static int allocated;
    if (allocated || tag != PU_STATIC || user || (unsigned)bytes > sizeof pool)
        rg_fail(RG_UNSUPPORTED_ROM);
    allocated = 1;
    return pool;
}

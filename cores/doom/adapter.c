#include "adapter.h"
#include <setjmp.h>
#include "doomdef.h"
#include "doomstat.h"
#include "d_main.h"
#include "d_loop.h"
#include "i_system.h"
#include "i_timer.h"
#include "s_sound.h"

#ifdef RG_DOOM_TEST
#include <stdarg.h>
#include <stdio.h>
#endif

void D_Display(void);

// Each new launch reloads .data and clears .bss. Return fatal engine errors
// through the active entry point so the runtime can unload the module.
static jmp_buf panic;
static enum RgResult failure;
_Noreturn void rg_fail(enum RgResult error)
{
    failure = error;
    longjmp(panic, 1);
}
void I_Error(char *msg, ...)
{
#ifdef RG_DOOM_TEST
    va_list ap;
    va_start(ap, msg);
    vfprintf(stderr, msg, ap);
    va_end(ap);
    fputc('\n', stderr);
#endif
    rg_fail(RG_BAD_ROM);
}
void dmc_fatal(const char *msg) { I_Error("%s", msg); }
void I_Quit(void) { rg_fail(RG_UNSUPPORTED_ROM); }

enum RgResult rg_open(const RgHost *services, uint32_t size)
{
    enum RgResult status = mount_wad(services, size);
    if (status != RG_OK) return status;
    if (setjmp(panic)) return failure;
    failure = RG_OK;
    singletics = true;
    D_DoomMain();
    return RG_OK;
}

enum RgResult rg_run(uint32_t buttons, const uint16_t **pixels)
{
    if (failure != RG_OK) return failure;
    if (setjmp(panic)) return failure;
    doom_buttons(buttons);
    TryRunTics();
    S_UpdateSounds(players[0].mo);
    D_Display();
    *pixels = doom_frame();
    return RG_OK;
}

uint32_t rg_save(enum RgSaveKind kind, void *out, uint32_t capacity)
{
    if (failure != RG_OK || kind != RG_STATE) return 0;
    return doom_save(out, capacity);
}

enum RgResult rg_load(enum RgSaveKind kind, const void *data, uint32_t size)
{
    if (kind != RG_STATE) return RG_BAD_SAVE;
    // A fatal WAD error during level setup leaves the engine unusable.
    if (failure != RG_OK) return failure;
    if (setjmp(panic)) return failure;
    return doom_restore(data, size);
}

int I_GetTime(void) { return gametic; }
int I_GetTimeMS(void) { return gametic / TICRATE * 1000 + gametic % TICRATE * 1000 / TICRATE; }
void I_InitTimer(void) {}
void I_Sleep(int ms) { I_Error("unexpected engine wait"); }
void I_WaitVBL(int count) {}
void I_Tactile(int on, int off, int total) {}

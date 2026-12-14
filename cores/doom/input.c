#include "adapter.h"
#include "doomdef.h"
#include "doomstat.h"
#include "doomkeys.h"
#include "d_event.h"
#include "fe.h"
#include "i_video.h"
#include "m_menu.h"
#include "pad.h"

volatile pad_t dmc_pad;
int II_PadAxis(int v, int max) { return 0; }

static uint32_t held;
static int pressed[RG_ACTION_COUNT];

void doom_reset_buttons(void)
{
    held = 0;
    for (unsigned i = 0; i < RG_ACTION_COUNT; ++i) pressed[i] = 0;
}

void doom_buttons(uint32_t buttons)
{
    held = buttons;
}

static int cycle_key(void)
{
    const player_t *p = &players[0];
    // The engine shares slot 1 between the fist and chainsaw.
    const unsigned current = p->readyweapon == wp_chainsaw ? wp_fist : p->readyweapon;
    for (unsigned i = 1; i <= 7; ++i) {
        unsigned slot = (current + i) % 7;
        if (p->weaponowned[slot]) return '1' + slot;
    }
    return 0;
}

static int action_key(unsigned action)
{
    static const int keys[RG_ACTION_COUNT] = {
        [RG_UP] = KEY_UPARROW, [RG_DOWN] = KEY_DOWNARROW,
        [RG_LEFT] = KEY_LEFTARROW, [RG_RIGHT] = KEY_RIGHTARROW,
        [RG_Y] = KEY_TAB, [RG_A] = KEY_FIRE, [RG_B] = KEY_RSHIFT,
        [RG_START] = KEY_ESCAPE, [RG_SELECT] = KEY_USE,
        [RG_L] = KEY_STRAFE_L, [RG_R] = KEY_STRAFE_R
    };
    if (menuactive) {
        if (action == RG_A || action == RG_START) return messageToPrint ? 'y' : KEY_ENTER;
        if (action == RG_SELECT || action == RG_B) {
            if (messageToPrint) return 'n';
            return fe.menu ? KEY_BACKSPACE : KEY_ESCAPE;
        }
    } else if (action == RG_X) {
        return cycle_key();
    }
    return keys[action];
}

void I_StartTic(void)
{
    // Release the key we originally sent even if that press changed menus.
    for (unsigned i = 0; i < RG_ACTION_COUNT; ++i) {
        int down = !!(held & (1u << i));
        if (down == !!pressed[i]) continue;
        int key = down ? action_key(i) : pressed[i];
        if (!key) continue;
        event_t event = {.type = down ? ev_keydown : ev_keyup, .data1 = key};
        D_PostEvent(&event);
        pressed[i] = down ? key : 0;
    }
}

// North-up, player-centred view of the lines discovered by the BSP renderer.
#include "doomdef.h"
#include "doomstat.h"
#include "doomkeys.h"
#include "am_map.h"
#include "p_mapdata.h"
#include "tables.h"
#include "video.h"
#include <string.h>

boolean automapactive;

boolean AM_Responder(event_t *event)
{
    if (event->type != ev_keydown || event->data1 != KEY_TAB || menuactive) return false;
    automapactive = !automapactive;
    return true;
}

void AM_Stop(void) { automapactive = false; }
void AM_Ticker(void) {}

static void line(int x, int y, int x2, int y2, uint16_t color)
{
    if ((x < 0 && x2 < 0) || (x >= LCD_W && x2 >= LCD_W) ||
        (y < 0 && y2 < 0) || (y >= LCD_VIEW_H && y2 >= LCD_VIEW_H)) return;
    int dx = __builtin_abs(x2 - x), sx = x < x2 ? 1 : -1;
    int dy = -__builtin_abs(y2 - y), sy = y < y2 ? 1 : -1;
    int error = dx + dy;
    for (;;) {
        if ((unsigned)x < LCD_W && (unsigned)y < LCD_VIEW_H) frame[y][x] = color;
        if (x == x2 && y == y2) break;
        int twice = 2 * error;
        if (twice >= dy) { error += dy; x += sx; }
        if (twice <= dx) { error += dx; y += sy; }
    }
}

void AM_Drawer(void)
{
    if (menuactive) return;
    const player_t *player = &players[displayplayer];
    const mobj_t *mo = player->mo;
    const int cx = LCD_W / 2, cy = LCD_VIEW_H / 2;
    const int px = mo->x >> FRACBITS, py = mo->y >> FRACBITS;
    memset(frame, 0, LCD_VIEW_H * sizeof frame[0]);
    for (int i = 0; i < numlines; ++i) {
        boolean seen = linemapped[i >> 3] & (1 << (i & 7));
        if (!seen && !player->powers[pw_allmap]) continue;
        dmc_line_t l;
        map_line(i, &l);
        if (l.flags & ML_DONTDRAW) continue;
        uint16_t color;
        if (!seen) color = rgb565(96, 96, 96);
        else if (l.back == DMC_NONE16 || (l.flags & ML_SECRET)) color = rgb565(248, 60, 44);
        else if (P_FloorHeight(l.front) != P_FloorHeight(l.back)) color = rgb565(200, 136, 60);
        else if (P_CeilingHeight(l.front) != P_CeilingHeight(l.back)) color = rgb565(240, 216, 48);
        else continue;
        int x = l.x1 - px, y = l.y1 - py;
        line(cx + (x >> 3), cy - (y >> 3), cx + ((x + l.dx) >> 3), cy - ((y + l.dy) >> 3), color);
    }
    unsigned angle = mo->angle >> ANGLETOFINESHIFT;
    int dx = (finecosine(angle) * 8) >> FRACBITS;
    int dy = (-finesine(angle) * 8) >> FRACBITS;
    line(cx - dx, cy - dy, cx + dx, cy + dy, 0xffff);
    for (int side = -1; side <= 1; side += 2)
        line(cx + dx, cy + dy, cx + side * dy / 2, cy - side * dx / 2, 0xffff);
}

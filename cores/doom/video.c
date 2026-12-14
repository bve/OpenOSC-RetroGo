#include "adapter.h"
#include "doomdef.h"
#include "fetch.h"
#include "i_video.h"
#include "r_strip.h"
#include "video.h"

uint16_t frame[LCD_H][LCD_W];

const uint16_t *doom_frame(void)
{
    return frame[0];
}

// The strip compositor sends columns in panel order. Store the converted
// pixels in the core so unchanged regions persist across ticks.
byte *I_VideoBuffer;
uint16_t pump_lut[256];
static int x, right, y, height, repeat;
void pump_begin(int x0, int x1, int y0, int y1, int flags)
{
    if (x0 < 0 || x1 >= LCD_W || x1 < x0 || y0 < 0 || y1 >= LCD_H || y1 < y0)
        rg_fail(RG_BAD_ROM);
    x = x0;
    right = x1;
    y = y0;
    height = y1 - y0 + 1;
    repeat = flags & PUMP_DOUBLE ? 2 : 1;
}
void pump_submit(const uint8_t *cols, int n)
{
    if (n < 0 || n > (right + 1 - x) / repeat) rg_fail(RG_BAD_ROM);
    for (; n; --n, cols += height) {
        if (repeat == 2) {
            for (int j = 0; j < height; ++j)
                frame[y + j][x] = frame[y + j][x + 1] = pump_lut[cols[j]];
        } else {
            for (int j = 0; j < height; ++j)
                frame[y + j][x] = pump_lut[cols[j]];
        }
        x += repeat;
    }
}
void pump_sync(int max) {}
int pump_pending(void) { return 0; }
void pump_end(void) {}
void I_SetPalette(int pal) { R_PaletteChanged(); pal_read(pal, pump_lut); }
void I_InitGraphics(void) {}
void I_UpdateNoBlit(void) {}
void I_FinishUpdate(void) {}

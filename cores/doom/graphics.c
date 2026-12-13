#include "wad.h"
#include "cache.h"
#include "fetch.h"
#include "img.h"
#include "trig_tables.h"
#include <string.h>

typedef struct {
    uint32_t offset, size;
    int16_t x, y;
    uint16_t width;
} Layer;
#include "graphics.h"

img_dir_t img;
uint8_t dmc_colormap[DMC_COLORMAP_ROWS * 256];

int img_init(void)
{
    char magic[4];
    wad_read(0, magic, sizeof magic);
    if (memcmp(magic, "IWAD", 4)) return IMG_E_HEADER;
    wad_read(OFFSET_COLORMAP, dmc_colormap, sizeof dmc_colormap);
    img.nmaps = 9;
    memcpy(img.sect, sections, sizeof sections);
    img.sect[DMC_SECT_FLATS].flags = COUNT(flats);
    return IMG_OK;
}

// The engine uses offsets for records in the current level and the small
// generated directories. The attract demo streams from the original lump.
enum { Demo = RG_SNAPSHOT_CAPACITY + sizeof directory };
void img_read(uint32_t pos, void *out, uint32_t n)
{
    if (pos < RG_SNAPSHOT_CAPACITY) {
        if (n > RG_SNAPSHOT_CAPACITY - pos) rg_fail(RG_BAD_ROM);
        memcpy(out, level_memory + pos, n);
    } else if (pos < Demo) {
        if (n > Demo - pos) rg_fail(RG_BAD_ROM);
        memcpy(out, directory + (pos - RG_SNAPSHOT_CAPACITY), n);
    } else {
        if (pos > Demo + SIZE_DEMO1 || n > Demo + SIZE_DEMO1 - pos) rg_fail(RG_BAD_ROM);
        wad_read(OFFSET_DEMO1 + (pos - Demo), out, n);
    }
}

void rec_get(uint32_t off, void *out, uint32_t n) { img_read(off, out, n); }
uint16_t rec_u16(uint32_t off) { uint16_t v; img_read(off, &v, 2); return v; }
uint32_t rec_u32(uint32_t off) { uint32_t v; img_read(off, &v, 4); return v; }
void rc_reset(void) {}
void fetch_reset(void) {}
void fetch_wait(int ticket) {}

int demo_get(int k, uint32_t *off, uint32_t *size)
{
    if (k) return -1;
    *off = Demo;
    *size = SIZE_DEMO1;
    return 0;
}

void pal_read(int pal, uint16_t *rgb565)
{
    if ((unsigned)pal >= DMC_PALETTE_COUNT) rg_fail(RG_BAD_ROM);
    for (unsigned i = 0; i < 256; i += 32) {
        uint8_t rgb[32][3];
        wad_read(OFFSET_PLAYPAL + pal * 768 + 3 * i, rgb, sizeof rgb);
        for (unsigned j = 0; j < 32; ++j)
            rgb565[i+j] = ((rgb[j][0] & 248) << 8) | ((rgb[j][1] & 252) << 3) | (rgb[j][2] >> 3);
    }
}

void wad_flat(int flat, uint8_t *out)
{
    if ((unsigned)flat >= COUNT(flats)) rg_fail(RG_BAD_ROM);
    for (unsigned y = 0; y < 32; ++y) {
        uint8_t row[64];
        wad_read(flats[flat] + y * 128, row, sizeof row);
        for (unsigned x = 0; x < 32; ++x) *out++ = row[x * 2];
    }
}

uint8_t flat_avg(int flat)
{
    // The solid floor fallback is unused by the textured E1 plans.
    uint8_t color;
    if ((unsigned)flat >= COUNT(flats)) rg_fail(RG_BAD_ROM);
    wad_read(flats[flat], &color, 1);
    return color;
}

void flat_finale(uint32_t off, uint8_t *buf, uint32_t n)
{
    wad_read(OFFSET_FLOOR4_8 + off, buf, n);
}

int tex_count(void) { return COUNT(textures); }
void tex_entry(int tex, dmc_texent_t *e)
{
    if ((unsigned)tex >= COUNT(textures)) rg_fail(RG_BAD_ROM);
    *e = textures[tex];
}

void patch_header(int id, dmc_patch_t *h)
{
    if ((unsigned)id >= COUNT(patches)) rg_fail(RG_BAD_ROM);
    *h = (dmc_patch_t){0};
    wad_read(patches[id], h, 8);
    if (h->width <= 0 || h->width > 320 || h->height <= 0 || h->height > 255)
        rg_fail(RG_BAD_ROM);
    h->xshift = half_width[id];
    h->ncols = (h->width + h->xshift) >> h->xshift;
}

static uint32_t column(uint32_t patch, unsigned x)
{
    uint32_t offset;
    wad_read(patch + 8 + x * 4, &offset, sizeof offset);
    return patch + offset;
}

// TEXTURE1 layers are in drawing order. A single patch uses the bytes
// immediately following the first post header, as in vanilla R_GetColumn.
void wad_wall(int tex, unsigned x, unsigned level, uint8_t *out)
{
    if ((unsigned)tex >= COUNT(textures)) rg_fail(RG_BAD_ROM);
    const dmc_texent_t *t = &textures[tex];
    // The WAD index uses data and colinfo for the first layer and layer count.
    const Layer *first = layers + t->data, *end = first + t->colinfo;
    const Layer *only = NULL;
    uint8_t pixels[128];
    unsigned height = t->height < 128 ? t->height : 128;
    for (const Layer *l = first; l < end; ++l) {
        if (x - l->x >= l->width) continue;
        if (only) { only = NULL; break; }
        only = l;
    }
    if (only) {
        uint32_t pos = column(only->offset, x - only->x) + 3;
        unsigned available = only->offset + only->size - pos;
        unsigned n = available < height ? available : height;
        if (!level && n == (1u << t->log2_sh)) {
            wad_read(pos, out, n);
            return;
        }
        wad_read(pos, pixels, n);
        if (n < height) memset(pixels + n, 0, height - n);
    } else {
        memset(pixels, 0, height);
        for (const Layer *l = first; l < end; ++l) {
            if (x - l->x >= l->width) continue;
            uint32_t pos = column(l->offset, x - l->x);
            for (;;) {
                uint8_t h[2];
                wad_read(pos, h, 2);
                if (h[0] == 255) break;
                int y = l->y + h[0], n = h[1];
                if (y < 0) { n += y; y = 0; }
                if (y + n > (int)height) n = (int)height - y;
                if (n > 0) wad_read(pos + 3, pixels + y, n);
                pos += h[1] + 4;
            }
        }
    }
    unsigned rows = 1u << t->log2_sh;
    for (unsigned y = 0; y < rows; y += 1u << level)
        *out++ = pixels[y < height ? y : y - height];
}

// WAD posts have a padding byte on either side of the pixel run.
static int posts(uint32_t pos, uint8_t *out)
{
    unsigned used = 0;
    for (;;) {
        uint8_t h[2];
        wad_read(pos, h, 2);
        out[used++] = h[0];
        if (h[0] == 255) return used;
        if (used + 1 + h[1] >= FETCH_COLBUF) rg_fail(RG_BAD_ROM);
        out[used++] = h[1];
        wad_read(pos + 3, out + used, h[1]);
        used += h[1];
        pos += h[1] + 4;
    }
}

int spr_col_request(int id, int x, uint8_t *out, int *len)
{
    if ((unsigned)id >= COUNT(patches) || (unsigned)x >= 320) rg_fail(RG_BAD_ROM);
    *len = posts(column(patches[id], x & ~half_width[id]), out);
    return 0;
}

void wad_posts(int masked, int id, unsigned x, uint8_t *out)
{
    if (!masked) {
        int len;
        spr_col_request(id, x, out, &len);
        return;
    }
    if ((unsigned)id >= COUNT(textures)) rg_fail(RG_BAD_ROM);
    const dmc_texent_t *t = &textures[id];
    for (unsigned i = 0; i < t->colinfo; ++i) {
        const Layer *l = &layers[t->data + i];
        if (x - l->x < l->width) {
            posts(column(l->offset, x - l->x), out);
            return;
        }
    }
    rg_fail(RG_BAD_ROM);
}

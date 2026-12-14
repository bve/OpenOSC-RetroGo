#include "wad.h"
#include "cache.h"
#include "fetch.h"
#include "img.h"
#include "trig_tables.h"
#include <string.h>

typedef struct { uint8_t id, masked, levels; } Texture;
typedef struct { uint16_t id, width; } Patch;
#include "graphics.h"

typedef struct {
    int16_t x, y;
    uint16_t patch;
} Layer;
_Static_assert(sizeof(Layer) == 6, "TEXTURE1 layer prefix");

static Layer layers[LAYER_COUNT];
static Lump walls[COUNT(patch_info)], demo;
static uint32_t patches[COUNT(patch_ids)], flats[COUNT(flat_ids)], palette, finale;
static dmc_texent_t textures[COUNT(texture_ids)];
img_dir_t img;
uint8_t dmc_colormap[DMC_COLORMAP_ROWS * 256];

// Resolve the TEXTURE1 patch lists once. The engine requests pixel columns
// throughout a frame, so keep the layer coordinates and patch offsets in RAM.
static void init_textures(void)
{
    Lump lump = wad_lump(LUMP_TEXTURE1);
    unsigned used = 0;
    for (unsigned i = 0; i < COUNT(patch_info); ++i)
        if (patch_info[i].width) walls[i] = wad_lump(patch_info[i].id);
    for (unsigned i = 0; i < COUNT(textures); ++i) {
        const Texture *spec = &texture_ids[i];
        uint32_t pos;
        wad_read(lump.offset + 4 + 4 * spec->id, &pos, 4);
        uint16_t header[5];
        if (pos > lump.size || lump.size - pos < 22) rg_fail(RG_BAD_ROM);
        wad_read(lump.offset + pos + 12, header, sizeof header);
        unsigned w = header[0], h = header[1], count = header[4];
        if (!w || !h || h > 128 || !count || count > COUNT(layers) - used ||
            count > (lump.size - pos - 22) / 10) rg_fail(RG_BAD_ROM);
        unsigned flags = spec->masked ? DMC_TF_MASKED | (1 << DMC_TF_BASE_SHIFT) : 0;
        textures[i] = (dmc_texent_t){used, w, h, flags, h == 1 ? 0 : 32 - __builtin_clz(h - 1),
                                     31 - __builtin_clz(w), spec->levels, count};
        for (unsigned j = 0; j < count; ++j) {
            Layer *layer = &layers[used++];
            wad_read(lump.offset + pos + 22 + 10 * j, layer, sizeof *layer);
            if (layer->patch >= COUNT(patch_info) || !patch_info[layer->patch].width)
                rg_fail(RG_BAD_ROM);
        }
    }
}

int img_init(void)
{
    wad_open_directory();
    palette = wad_lump(LUMP_PLAYPAL).offset;
    finale = wad_lump(LUMP_FLOOR4_8).offset;
    demo = wad_lump(LUMP_DEMO1);
    wad_read(wad_lump(LUMP_COLORMAP).offset, dmc_colormap, sizeof dmc_colormap);
    for (unsigned i = 0; i < COUNT(patches); ++i) patches[i] = wad_lump(patch_ids[i]).offset;
    for (unsigned i = 0; i < COUNT(flats); ++i) flats[i] = wad_lump(flat_ids[i]).offset;
    init_textures();
    img.nmaps = 9;
    memcpy(img.sect, sections, sizeof sections);
    img.sect[DMC_SECT_FLATS].flags = COUNT(flats);
    return IMG_OK;
}

// The engine uses offsets for records in the current level and the small
// generated directories. The attract demo streams from the original lump.
enum { Demo = LEVEL_CAPACITY + sizeof directory };
void img_read(uint32_t pos, void *out, uint32_t n)
{
    if (pos < LEVEL_CAPACITY) {
        if (n > LEVEL_CAPACITY - pos) rg_fail(RG_BAD_ROM);
        memcpy(out, level_memory + pos, n);
    } else if (pos < Demo) {
        if (n > Demo - pos) rg_fail(RG_BAD_ROM);
        memcpy(out, directory + (pos - LEVEL_CAPACITY), n);
    } else {
        if (pos > Demo + demo.size || n > Demo + demo.size - pos) rg_fail(RG_BAD_ROM);
        wad_read(demo.offset + (pos - Demo), out, n);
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
    *size = demo.size;
    return 0;
}

void pal_read(int pal, uint16_t *rgb565)
{
    if ((unsigned)pal >= DMC_PALETTE_COUNT) rg_fail(RG_BAD_ROM);
    for (unsigned i = 0; i < 256; i += 32) {
        uint8_t rgb[32][3];
        wad_read(palette + pal * 768 + 3 * i, rgb, sizeof rgb);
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
    wad_read(finale + off, buf, n);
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
        if (x - l->x >= patch_info[l->patch].width) continue;
        if (only) { only = NULL; break; }
        only = l;
    }
    if (only) {
        uint32_t pos = column(walls[only->patch].offset, x - only->x) + 3;
        unsigned available = walls[only->patch].offset + walls[only->patch].size - pos;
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
            if (x - l->x >= patch_info[l->patch].width) continue;
            uint32_t pos = column(walls[l->patch].offset, x - l->x);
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
        if (x - l->x < patch_info[l->patch].width) {
            posts(column(walls[l->patch].offset, x - l->x), out);
            return;
        }
    }
    rg_fail(RG_BAD_ROM);
}

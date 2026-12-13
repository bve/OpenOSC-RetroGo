#include "wad.h"
#include "wad_crc.h"
#include "crc32.h"
#include "nor.h"
#include <string.h>

uint8_t *level_memory;

// Match 4 KiB FAT sectors. The slot directory keeps the renderer's frequent
// short reads O(1) on hits. Only a miss needs an LRU scan.
enum { Page = 4096, Local = 44, Slots = Local + RG_SNAPSHOT_CAPACITY / Page };
static uint8_t local[Local][Page];
static uint8_t *pages[Slots];
static unsigned slots;
static uint8_t resident[sizeof page_crc / sizeof *page_crc];
static const RgHost *host;
static uint32_t used[Slots], access_count;
static uint16_t tags[Slots];

enum RgResult mount_wad(const RgHost *services, uint32_t size)
{
    if (size != WAD_SIZE) return RG_BAD_ROM;
    const RgHostV3 *v3 = (const RgHostV3 *)services;
    if (!v3 || !v3->base.read_rom || !v3->workspace ||
        (uintptr_t)v3->workspace % 4 || v3->workspace_bytes < RG_SNAPSHOT_CAPACITY)
        return RG_UNSUPPORTED_ROM;
    host = services;
    level_memory = v3->workspace;
    for (unsigned i = 0; i < Local; ++i) pages[i] = local[i];
    for (unsigned i = Local; i < Slots; ++i)
        pages[i] = level_memory + RG_SNAPSHOT_CAPACITY - (i + 1 - Local) * Page;
    slots = Slots;
    memset(resident, 0xff, sizeof resident);
    memset(used, 0, sizeof used);
    access_count = 0;
    memset(tags, 0xff, sizeof tags);
    return RG_OK;
}

// Grow the cache down from the end of the workspace. Release those
// pages before building a level and reclaim its unused space afterwards.
void wad_cache_limit(unsigned level_bytes)
{
    unsigned next = Local + (RG_SNAPSHOT_CAPACITY - level_bytes) / Page;
    for (unsigned i = next; i < slots; ++i) {
        if (tags[i] != UINT16_MAX) resident[tags[i]] = 0xff;
        tags[i] = UINT16_MAX;
        used[i] = 0;
    }
    slots = next;
}

static const uint8_t *load(unsigned index)
{
    unsigned slot = resident[index];
    if (slot < slots) {
        used[slot] = ++access_count;
        return pages[slot];
    }
    slot = 0;
    for (unsigned i = 1; i < slots; ++i)
        if (access_count - used[i] > access_count - used[slot]) slot = i;
    if (tags[slot] != UINT16_MAX) resident[tags[slot]] = 0xff;
    uint8_t *p = pages[slot];
    const unsigned start = index * Page;
    const unsigned count = WAD_SIZE - start < Page ? WAD_SIZE - start : Page;
    if (host->read_rom(host->context, start, p, count)) rg_fail(RG_ROM_IO);
    if (crc32_buf(p, count) != page_crc[index]) rg_fail(RG_BAD_ROM);
    resident[index] = slot;
    tags[slot] = index;
    used[slot] = ++access_count;
    return p;
}

void wad_read(uint32_t pos, void *out, uint32_t n)
{
    if (pos > WAD_SIZE || n > WAD_SIZE - pos) rg_fail(RG_BAD_ROM);
    uint8_t *dst = out;
    if (n && n <= Page - pos % Page) {
        memcpy(dst, load(pos / Page) + pos % Page, n);
        return;
    }
    while (n) {
        unsigned offset = pos % Page;
        unsigned take = n < Page - offset ? n : Page - offset;
        memcpy(dst, load(pos / Page) + offset, take);
        dst += take;
        pos += take;
        n -= take;
    }
}

// All graphics reads complete synchronously.
bool nor_done(int ticket) { return true; }
void nor_col_wait(void) {}
int dmc_demo_open(const char *name, uint32_t *size) { return -1; }
void dmc_demo_read(uint32_t off, void *dst, uint32_t n) { rg_fail(RG_BAD_ROM); }

#include "wad.h"
#include "wad_crc.h"
#include "crc32.h"
#include "nor.h"
#include <string.h>

_Alignas(4) uint8_t level_memory[LEVEL_CAPACITY];

// Read complete FAT sectors, but track which 1 KiB blocks the renderer
// actually uses. Unused neighbours are the first candidates for eviction.
enum {
    Page = 4096, Block = 1024, PerPage = Page / Block,
    Base = RG_CARTRIDGE_WORKSPACE_CAPACITY / Block,
    Slots = 255, Unused = 255, Prefetch = 16
};
_Static_assert(Prefetch >= PerPage && Base > Prefetch && Base < Slots, "cache capacity");
_Static_assert(Slots - Base <= LEVEL_CAPACITY / Block, "level buffer capacity");
_Alignas(4) static uint8_t sector[Page];
static uint8_t resident[COUNT(page_crc) * PerPage];
static const RgHostV3 *host;
static unsigned slots, access_count;
static uint8_t prefetched[Slots];
static uint32_t used[Slots];
static uint16_t tags[Slots];

static uint8_t *block_data(unsigned slot)
{
    if (slot < Base) return (uint8_t *)host->workspace + slot * Block;
    return level_memory + LEVEL_CAPACITY - (slot - Base + 1) * Block;
}

enum RgResult mount_wad(const RgHost *services, uint32_t size)
{
    if (size != WAD_SIZE) return RG_BAD_ROM;
    const RgHostV3 *v3 = (const RgHostV3 *)services;
    if (!v3 || !v3->base.read_rom || !v3->workspace ||
        (uintptr_t)v3->workspace % 4 || v3->workspace_bytes < RG_CARTRIDGE_WORKSPACE_CAPACITY)
        return RG_UNSUPPORTED_ROM;
    host = v3;
    slots = Slots;
    memset(resident, 0xff, sizeof resident);
    memset(used, 0, sizeof used);
    access_count = 0;
    memset(tags, 0xff, sizeof tags);
    return RG_OK;
}

// Grow the cache down from the end of the level buffer. Release those
// pages before building a level and reclaim its unused space afterwards.
void wad_cache_limit(unsigned level_bytes)
{
    unsigned next = Base + (LEVEL_CAPACITY - level_bytes) / Block;
    if (next > Slots) next = Slots;
    for (unsigned i = next; i < slots; ++i) {
        if (tags[i] != UINT16_MAX) resident[tags[i]] = Unused;
        tags[i] = UINT16_MAX;
        used[i] = 0;
    }
    slots = next;
}

static unsigned victim(void)
{
    // Reserve room for recent neighbours, then evict the oldest unused
    // block before displacing one that the renderer actually requested.
    unsigned oldest = Slots, unused = Slots, count = 0;
    for (unsigned i = 0; i < slots; ++i) {
        if (tags[i] == UINT16_MAX) return i;
        if (prefetched[i]) {
            ++count;
            if (unused == Slots || access_count - used[i] > access_count - used[unused]) unused = i;
        } else if (oldest == Slots || access_count - used[i] > access_count - used[oldest]) {
            oldest = i;
        }
    }
    return count >= Prefetch ? unused : oldest;
}

static void fill(unsigned block)
{
    unsigned start = block / PerPage * Page;
    unsigned count = WAD_SIZE - start < Page ? WAD_SIZE - start : Page;
    if (host->base.read_rom(host->base.context, start, sector, count)) rg_fail(RG_ROM_IO);
    if (crc32_buf(sector, count) != page_crc[start / Page]) rg_fail(RG_BAD_ROM);
    for (unsigned pos = 0; pos < count; pos += Block) {
        unsigned index = (start + pos) / Block;
        unsigned slot = resident[index];
        if (slot == Unused) {
            slot = victim();
            if (tags[slot] != UINT16_MAX) resident[tags[slot]] = Unused;
            memcpy(block_data(slot), sector + pos, Block);
            resident[index] = slot;
            tags[slot] = index;
            prefetched[slot] = 1;
        }
        if (prefetched[slot]) used[slot] = ++access_count;
    }
}

static const uint8_t *load(unsigned index)
{
    if (resident[index] == Unused) fill(index);
    unsigned slot = resident[index];
    prefetched[slot] = 0;
    used[slot] = ++access_count;
    return block_data(slot);
}

void wad_read(uint32_t pos, void *out, uint32_t n)
{
    if (pos > WAD_SIZE || n > WAD_SIZE - pos) rg_fail(RG_BAD_ROM);
    uint8_t *dst = out;
    if (n && n <= Block - pos % Block) {
        memcpy(dst, load(pos / Block) + pos % Block, n);
        return;
    }
    while (n) {
        unsigned offset = pos % Block;
        unsigned take = n < Block - offset ? n : Block - offset;
        memcpy(dst, load(pos / Block) + offset, take);
        dst += take;
        pos += take;
        n -= take;
    }
}

static uint32_t directory_start, lump_count;

void wad_open_directory(void)
{
    struct { char magic[4]; uint32_t count, offset; } header;
    wad_read(0, &header, sizeof header);
    if (memcmp(header.magic, "IWAD", 4) || header.offset > WAD_SIZE ||
        header.count > (WAD_SIZE - header.offset) / 16) rg_fail(RG_BAD_ROM);
    directory_start = header.offset;
    lump_count = header.count;
}

Lump wad_lump(unsigned id)
{
    if (id >= lump_count) rg_fail(RG_BAD_ROM);
    Lump lump;
    wad_read(directory_start + 16 * id, &lump, sizeof lump);
    if (lump.offset > WAD_SIZE || lump.size > WAD_SIZE - lump.offset) rg_fail(RG_BAD_ROM);
    return lump;
}

// All graphics reads complete synchronously.
bool nor_done(int ticket) { return true; }
void nor_col_wait(void) {}
int dmc_demo_open(const char *name, uint32_t *size) { return -1; }
void dmc_demo_read(uint32_t off, void *dst, uint32_t n) { rg_fail(RG_BAD_ROM); }

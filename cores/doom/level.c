// SPDX-License-Identifier: GPL-2.0-or-later
// Build the DMC100 engine's level records from the original Doom map lumps.
// Record layout and spawn ordering follow DMC100-Doom tools/conv/maps.py.
#include "wad.h"
#include "doomdata.h"
#include "p_mobj.h"
#include "rec.h"
#include "fetch.h"
#include <string.h>

typedef struct {
    uint16_t marker;
    uint16_t things, mutable_count, tag_count, clip_count, par;
    const uint16_t *mutable_sectors, *tags, *clip;
    dmc_plan_t plans[3];
} Level;
#include "levels.h"

static const Level *level;
static Lump lumps[ML_BLOCKMAP];
static unsigned used;

static void *allocate(unsigned bytes)
{
    bytes = (bytes + 3) & ~3u;
    if (bytes > LEVEL_CAPACITY - used) rg_fail(RG_BAD_ROM);
    used += bytes;
    return level_memory + used - bytes;
}

static void *stream(unsigned id, unsigned bytes)
{
    M.st[id] = used;
    return allocate(bytes);
}

#define RECORDS(id, type, count) ((type *)stream(DMC_ST_##id, sizeof(type) * (count)))
#define SIZE(lump) (lumps[ML_##lump - 1].size)
#define READ(lump, i, dst) wad_read(lumps[ML_##lump - 1].offset + (i) * sizeof(dst), &(dst), sizeof(dst))

static unsigned lookup(const char names[][8], unsigned count, const char name[8])
{
    char upper[8];
    for (int i = 0; i < 8; ++i)
        upper[i] = name[i] >= 'a' && name[i] <= 'z' ? name[i] - 'a' + 'A' : name[i];
    for (unsigned i = 0; i < count; ++i)
        if (!memcmp(names[i], upper, 8)) return i + 1;
    rg_fail(RG_BAD_ROM);
}

static unsigned texture(const char name[8])
{
    // Doom treats texture zero (AASTINKY in DOOM1.WAD) as missing.
    return name[0] == '-' || !memcmp(name, "AASTINKY", 8) ? 0 : lookup(textures, COUNT(textures), name);
}

static unsigned flat(const char name[8])
{
    return !memcmp(name, "F_SKY1", 7) ? 0 : lookup(flats, COUNT(flats), name);
}

static int switch_texture(unsigned id) { return id && is_switch[id - 1]; }

static void translations(void)
{
    // E1's entire set fits in the engine's one-byte local indices.
    M.ntex = COUNT(textures);
    M.nflat = COUNT(flats);
    uint16_t *tex = RECORDS(TEXXLAT, uint16_t, M.ntex + 1);
    uint16_t *pic = RECORDS(FLATXLAT, uint16_t, M.nflat + 1);
    for (int i = 0; i <= M.ntex; ++i) tex[i] = i - 1;
    for (int i = 0; i <= M.nflat; ++i) pic[i] = i - 1;
}

static unsigned tag_index(unsigned value)
{
    if (!value) return 0;
    for (unsigned i = 0; i < M.ntags; ++i)
        if (level->tags[i] == value) return i + 1;
    rg_fail(RG_BAD_ROM);
}

static void tags(const dmc_sector_t *sectors)
{
    dmc_range_t *ranges = RECORDS(TAGS, dmc_range_t, M.ntags + 1);
    uint16_t *list = allocate(2 * M.nsectors);
    unsigned count = 0;
    for (unsigned t = 1; t <= M.ntags; ++t) {
        ranges[t].first = count;
        for (unsigned i = 0; i < M.nsectors; ++i)
            if (sectors[i].tag == t) list[count++] = i;
        ranges[t].count = count - ranges[t].first;
    }
    M.tagval = used;
    uint16_t *values = allocate(2 * (M.ntags + 1));
    memcpy(values + 1, level->tags, 2 * M.ntags);
}

static unsigned clamp_cell(int x, int length)
{
    x >>= 7;
    return x < 0 ? 0 : x >= length ? length - 1 : x;
}

// Group lines in WAD order. A sector pair blocks sound only when all
// two-sided lines between them have ML_SOUNDBLOCK.
static void group_lines(dmc_line_t *lines, dmc_sector_t *sectors)
{
    dmc_secextra_t *extra = RECORDS(SECEXTRA, dmc_secextra_t, M.nsectors);
    // Count each boundary once per sector, then fill its contiguous range
    // in WAD order. This avoids scanning every line for every sector.
    for (unsigned i = 0; i < M.nsectors; ++i) {
        sectors[i].firstline = M.nseclines;
        M.nseclines += sectors[i].linecount;
        sectors[i].linecount = 0;
    }
    uint16_t *members = RECORDS(SECLINES, uint16_t, M.nseclines);
    for (unsigned i = 0; i < M.nlines; ++i) {
        const dmc_line_t *l = &lines[i];
        dmc_sector_t *front = &sectors[l->front];
        members[front->firstline + front->linecount++] = i;
        if (l->back != DMC_NONE16 && l->back != l->front) {
            dmc_sector_t *back = &sectors[l->back];
            members[back->firstline + back->linecount++] = i;
        }
    }
    dmc_range_t *ranges = RECORDS(SNDADJ, dmc_range_t, M.nsectors);
    uint16_t *adj = allocate(4 * M.nlines);
    unsigned adjacent = 0;
    for (int s = 0; s < M.nsectors; ++s) {
        dmc_sector_t *sec = &sectors[s];
        int left = INT16_MAX, bottom = INT16_MAX, top = INT16_MIN, right = INT16_MIN;
        ranges[s].first = adjacent;
        for (unsigned i = 0; i < sec->linecount; ++i) {
            const dmc_line_t *l = &lines[members[sec->firstline + i]];
            for (int end = 0; end < 2; ++end) {
                int x = l->x1 + end * l->dx, y = l->y1 + end * l->dy;
                if (x < left) left = x;
                else if (x > right) right = x;
                if (y < bottom) bottom = y;
                else if (y > top) top = y;
            }
            if (!(l->flags & ML_TWOSIDED) || l->front == l->back) continue;
            unsigned other = l->front == s ? l->back : l->front;
            unsigned j = ranges[s].first;
            while (j < adjacent && (adj[j] & ~DMC_SNDADJ_BLOCK) < other) ++j;
            if (j == adjacent || (adj[j] & ~DMC_SNDADJ_BLOCK) != other) {
                memmove(adj + j + 1, adj + j, 2 * (adjacent - j));
                adj[j] = other | DMC_SNDADJ_BLOCK;
                ++adjacent;
            }
            if (!(l->flags & ML_SOUNDBLOCK)) adj[j] = other;
        }
        ranges[s].count = adjacent - ranges[s].first;
        extra[s] = (dmc_secextra_t){{
            clamp_cell(top - M.bmap_oy + 32, M.bmap_rows),
            clamp_cell(bottom - M.bmap_oy - 32, M.bmap_rows),
            clamp_cell(left - M.bmap_ox - 32, M.bmap_cols),
            clamp_cell(right - M.bmap_ox + 32, M.bmap_cols)},
            (right + left) >> 1, (top + bottom) >> 1};
    }
    used = (M.st[DMC_ST_SNDADJ] + 4 * M.nsectors + 2 * adjacent + 3) & ~3u;
}

static void geometry(dmc_ssector_t *sub)
{
    dmc_sector_t *sectors = RECORDS(SECTORS, dmc_sector_t, M.nsectors);
    for (unsigned i = 0; i < M.nsectors; ++i) {
        mapsector_t s;
        READ(SECTORS, i, s);
        sectors[i] = (dmc_sector_t){s.floorheight, s.ceilingheight, s.lightlevel,
            flat(s.floorpic), flat(s.ceilingpic), s.special, tag_index(s.tag), DMC_NONE8};
    }
    for (unsigned i = 0; i < M.nmutable; ++i) sectors[level->mutable_sectors[i]].overlay = i;
    tags(sectors);

    dmc_side_t *sides = RECORDS(SIDES, dmc_side_t, M.nsides);
    dmc_line_t *lines = RECORDS(LINES, dmc_line_t, M.nlines);
    dmc_linesides_t *pair = RECORDS(LINESIDES, dmc_linesides_t, M.nlines);
    dmc_seg_t *segs = RECORDS(SEGS, dmc_seg_t, M.nsegs);
    uint16_t *scroll = RECORDS(SPECIALS, uint16_t, M.nlines);
    uint16_t *sector = allocate(2 * M.nsides);
    mapvertex_t *vertices = allocate(SIZE(VERTEXES));
    wad_read(lumps[ML_VERTEXES - 1].offset, vertices, SIZE(VERTEXES));
    unsigned nverts = SIZE(VERTEXES) / sizeof(*vertices);
    for (unsigned i = 0; i < M.nsides; ++i) {
        mapsidedef_t s;
        READ(SIDEDEFS, i, s);
        if ((unsigned)s.sector >= M.nsectors) rg_fail(RG_BAD_ROM);
        sector[i] = s.sector;
        sides[i] = (dmc_side_t){s.textureoffset, s.rowoffset, texture(s.toptexture),
            texture(s.bottomtexture), texture(s.midtexture), DMC_NONE8};
    }
    for (unsigned i = 0; i < M.nlines; ++i) {
        maplinedef_t l;
        READ(LINEDEFS, i, l);
        unsigned a = l.sidenum[0], b = (uint16_t)l.sidenum[1];
        if ((unsigned)l.v1 >= nverts || (unsigned)l.v2 >= nverts || a >= M.nsides ||
            (b >= M.nsides && (b != DMC_NONE16 || (l.flags & ML_TWOSIDED)))) rg_fail(RG_BAD_ROM);
        pair[i] = (dmc_linesides_t){{a, b}};
        mapvertex_t p = vertices[l.v1], q = vertices[l.v2];
        lines[i] = (dmc_line_t){p.x, p.y, q.x - p.x, q.y - p.y, sector[a],
            b == DMC_NONE16 ? DMC_NONE16 : sector[b], l.flags, l.special,
            l.special ? tag_index(l.tag) : 0, l.special ? M.nspeclines++ : DMC_NONE8};
        ++sectors[sector[a]].linecount;
        if (b != DMC_NONE16 && sector[b] != sector[a]) ++sectors[sector[b]].linecount;
        if (l.special == 48) scroll[M.nscrollers++] = i;
        dmc_side_t *s = &sides[a];
        if (l.special && (switch_texture(s->top) || switch_texture(s->bottom) || switch_texture(s->mid)))
            s->switch_slot = M.nswitches++;
    }
    for (unsigned i = 0; i < M.nsegs; ++i) {
        mapseg_t seg;
        READ(SEGS, i, seg);
        if ((unsigned)seg.linedef >= M.nlines || (unsigned)seg.side > 1 ||
            (unsigned)seg.v1 >= nverts || (unsigned)seg.v2 >= nverts) rg_fail(RG_BAD_ROM);
        unsigned side = pair[seg.linedef].side[seg.side];
        if (side >= M.nsides) rg_fail(RG_BAD_ROM);
        dmc_line_t *l = &lines[seg.linedef];
        unsigned flags = (seg.side ? DMC_SEG_SIDE : 0) | (sides[side].mid ? DMC_SEG_HASMID : 0);
        mapvertex_t p = vertices[seg.v1], q = vertices[seg.v2];
        segs[i] = (dmc_seg_t){p.x, p.y, q.x, q.y, seg.angle, seg.offset, seg.linedef | flags,
            l->flags & ML_TWOSIDED ? (seg.side ? l->front : l->back) : DMC_NONE16};
    }
    for (unsigned i = 0; i < M.nssectors; ++i) {
        mapsubsector_t s;
        READ(SSECTORS, i, s);
        if (s.numsegs <= 0 || s.firstseg < 0 || s.firstseg + s.numsegs > M.nsegs) rg_fail(RG_BAD_ROM);
        unsigned line = segs[s.firstseg].line;
        dmc_line_t *l = &lines[line & DMC_SEG_LINE_MASK];
        sub[i] = (dmc_ssector_t){s.firstseg, s.numsegs, line & DMC_SEG_SIDE ? l->back : l->front};
    }
    used = (M.st[DMC_ST_SPECIALS] + 2 * M.nscrollers + 3) & ~3u;
    group_lines(lines, sectors);
}

static void blockmap(void)
{
    int16_t header[4];
    READ(BLOCKMAP, 0, header);
    M.bmap_ox = header[0];
    M.bmap_oy = header[1];
    M.bmap_cols = header[2];
    M.bmap_rows = header[3];
    if (!M.bmap_cols || !M.bmap_rows || (unsigned)M.bmap_cols * M.bmap_rows > SIZE(BLOCKMAP) / 2)
        rg_fail(RG_BAD_ROM);
    unsigned n = SIZE(BLOCKMAP) - sizeof header;
    wad_read(lumps[ML_BLOCKMAP - 1].offset + sizeof header, stream(DMC_ST_BLOCKMAP, n), n);
    wad_read(lumps[ML_REJECT - 1].offset, stream(DMC_ST_REJECT, SIZE(REJECT)), SIZE(REJECT));
}

static int node_side(const dmc_node_t *node, int x, int y)
{
    if (!node->dx) return x <= node->x ? node->dy > 0 : node->dy < 0;
    if (!node->dy) return y <= node->y ? node->dx < 0 : node->dx > 0;
    return node->dx * (y - node->y) >= node->dy * (x - node->x);
}

static void build_grid(const dmc_node_t *nodes)
{
    uint16_t *grid = RECORDS(GRID, uint16_t, M.bmap_cols * M.bmap_rows);
    // Descend only while every corner of the expanded cell is on one side.
    for (int by = 0; by < M.bmap_rows; ++by) {
        for (int bx = 0; bx < M.bmap_cols; ++bx) {
            unsigned k = M.root;
            int x = M.bmap_ox + bx * 128 + 64, y = M.bmap_oy + by * 128 + 64;
            while (!(k & NF_SUBSECTOR)) {
                const dmc_node_t *n = &nodes[k];
                int d = n->dx * (y - n->y) - n->dy * (x - n->x);
                int margin = (64 + DMC_GRID_MARGIN) * (__builtin_abs(n->dx) + __builtin_abs(n->dy));
                if (d >= -margin && d <= margin) break;
                k = n->child[d > 0];
            }
            *grid++ = k;
        }
    }
}

static void thing_lists(const dmc_thing_t *things, int sectors)
{
    unsigned count = sectors ? M.nsectors : M.bmap_cols * M.bmap_rows;
    uint16_t *list = stream(sectors ? DMC_ST_SECTHINGS : DMC_ST_CELLTHINGS,
                            2 * (count + 1 + M.nthings));
    unsigned scratch = used;
    memset(list, 0, 2 * (count + 1));
    uint16_t *key = allocate(2 * M.nthings);
    for (int i = 0; i < M.nthings; ++i) {
        const dmc_thing_t *t = &things[i];
        unsigned flags = DMC_MOBJ_FLAGS(&dmc_mobjinfo[t->type]);
        int x = (t->x - M.bmap_ox) >> 7, y = (t->y - M.bmap_oy) >> 7;
        key[i] = DMC_NONE16;
        if (sectors) {
            if (!(flags & MF_NOSECTOR)) key[i] = t->sector;
        } else if (!(flags & MF_NOBLOCKMAP) && (unsigned)x < M.bmap_cols && (unsigned)y < M.bmap_rows)
            key[i] = y * M.bmap_cols + x;
        if (key[i] != DMC_NONE16) ++list[key[i]];
    }
    for (unsigned i = 1; i <= count; ++i) list[i] += list[i - 1];
    // Inserting backwards preserves the engine's reverse spawn order.
    for (int i = 0; i < M.nthings; ++i)
        if (key[i] != DMC_NONE16) list[count + 1 + --list[key[i]]] = i;
    used = scratch;
}

static void objects(const dmc_node_t *nodes, const dmc_ssector_t *sub)
{
    dmc_thing_t *things = RECORDS(THINGS, dmc_thing_t, M.nthings);
    uint16_t *monsters = RECORDS(MONSTERS, uint16_t, M.nthings);
    dmc_teledest_t *dest = RECORDS(TELEDEST, dmc_teledest_t, M.nthings);
    unsigned count = 0;
    uint8_t rng[3] = {0};
    for (unsigned i = 0; i < SIZE(THINGS) / sizeof(mapthing_t); ++i) {
        mapthing_t t;
        READ(THINGS, i, t);
        if (t.type != 1 && (t.type <= 4 || t.type == 11 || (t.options & DMC_OPT_NOT_SP))) continue;
        unsigned type = MT_PLAYER;
        if (t.type != 1)
            while (type < COUNT(editor_id) && editor_id[type] != t.type) ++type;
        if (type >= COUNT(editor_id) || count >= M.nthings) rg_fail(RG_BAD_ROM);
        unsigned k = M.root;
        while (!(k & NF_SUBSECTOR)) k = nodes[k].child[node_side(&nodes[k], t.x, t.y)];
        unsigned sec = sub[k & ~NF_SUBSECTOR].sector;
        things[count] = (dmc_thing_t){t.x, t.y, sec, type, (t.angle / 45) & 7, t.options & 31,
                                     {rng[0], rng[1], rng[2]}};
        const dmc_state_t *state = &dmc_states[dmc_mobjinfo[type].spawnstate];
        for (int g = 0; g < 3; ++g)
            if (type == MT_PLAYER || (t.options & DMC_GROUP_BIT(g)))
                rng[g] += 1 + (type != MT_PLAYER && DMC_STATE_TICS(state) > 0);
        if (state->action == DMC_ACT_A_Look) *monsters++ = count;
        if (type == MT_TELEPORTMAN) {
            unsigned j = M.nteledest++;
            while (j && dest[j - 1].sector > sec) { dest[j] = dest[j - 1]; --j; }
            dest[j] = (dmc_teledest_t){sec, count};
        }
        ++count;
    }
    if (count != M.nthings) rg_fail(RG_BAD_ROM);
    used = (M.st[DMC_ST_TELEDEST] + M.nteledest * sizeof(*dest) + 3) & ~3u;
    uint16_t *clip = RECORDS(ZCLIP, uint16_t, level->clip_count + 1);
    clip[0] = level->clip_count;
    memcpy(clip + 1, level->clip, 2 * level->clip_count);
    thing_lists(things, 0);
    thing_lists(things, 1);
}

int map_find(int episode, int map)
{
    return episode == 1 && map >= 1 && map <= (int)COUNT(levels) ? map - 1 : -1;
}

const dmc_plan_t *level_plan(unsigned map, unsigned skill)
{
    if (!map || map > COUNT(levels) || skill > sk_hard) return NULL;
    return &levels[map - 1].plans[DMC_SKILL_GROUP(skill)];
}

void map_load(int k, int g)
{
    if ((unsigned)k >= COUNT(levels) || (unsigned)g >= 3) rg_fail(RG_BAD_ROM);
    level = &levels[k];
    wad_cache_limit(LEVEL_CAPACITY);
    for (unsigned i = 0; i < ML_BLOCKMAP; ++i)
        lumps[i] = wad_lump(level->marker + i + 1);
    used = 0;
    memset(level_memory, 0, LEVEL_CAPACITY);
    M = (dmc_map_t){
        .episode = 1, .map = k + 1, .next = k == 7 ? 0 : k == 8 ? 4 : k + 2, .secret_next = 9,
        .sky = SKY_ID, .par_seconds = level->par, .name_string = DMC_STR_HUSTR_E1M1 + k,
        .nlines = SIZE(LINEDEFS) / sizeof(maplinedef_t), .nsides = SIZE(SIDEDEFS) / sizeof(mapsidedef_t),
        .nsegs = SIZE(SEGS) / sizeof(mapseg_t), .nssectors = SIZE(SSECTORS) / sizeof(mapsubsector_t),
        .nnodes = SIZE(NODES) / sizeof(mapnode_t), .nsectors = SIZE(SECTORS) / sizeof(mapsector_t),
        .nthings = level->things, .nmutable = level->mutable_count, .ntags = level->tag_count,
        .plan = level->plans[g]
    };
    // Retro-Go has dedicated storage for decoded flats on every map.
    M.plan.k = FLAT_SLOTS_MAX;
    M.root = M.nnodes - 1;
    blockmap();
    translations();
    dmc_node_t *nodes = RECORDS(NODES, dmc_node_t, M.nnodes);
    dmc_nodebb_t *boxes = RECORDS(NODEBB, dmc_nodebb_t, M.nnodes);
    for (unsigned i = 0; i < M.nnodes; ++i) {
        mapnode_t n;
        READ(NODES, i, n);
        for (int j = 0; j < 2; ++j) {
            unsigned child = n.children[j];
            if (child & NF_SUBSECTOR ? (child & ~NF_SUBSECTOR) >= M.nssectors : child >= i)
                rg_fail(RG_BAD_ROM);
        }
        nodes[i] = (dmc_node_t){n.x, n.y, n.dx, n.dy, {n.children[0], n.children[1]}};
        memcpy(boxes[i].bbox, n.bbox, sizeof n.bbox);
    }
    dmc_ssector_t *sub = RECORDS(SSECTORS, dmc_ssector_t, M.nssectors);
    geometry(sub);
    build_grid(nodes);
    objects(nodes, sub);
    wad_cache_limit(used);
}

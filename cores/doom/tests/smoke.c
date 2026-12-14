#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "adapter.h"
#include "d_event.h"
#include "doomdef.h"
#include "doomstat.h"
#include "d_loop.h"
#include "g_game.h"
#include "m_menu.h"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "Doom check failed at line %d: %s\n", __LINE__, #expr); exit(1); \
} } while (0)
#define KEY(action) (1u << (action))

static unsigned reads, size, corrupt, io_error;
// Rolling hashes cover every pixel of each tick.
static uint32_t sequence;

static int read_rom(void *file, uint32_t pos, void *dst, uint32_t n)
{
    CHECK(pos <= size && n <= size - pos);
    ++reads;
    if (io_error || fseek(file, pos, SEEK_SET) || fread(dst, 1, n, file) != n) return 1;
    if (corrupt) ((uint8_t *)dst)[0] ^= 1;
    return 0;
}

static uint32_t tick(unsigned buttons)
{
    int before = gametic;
    const uint16_t *pixels = NULL;
    CHECK(rg_run(buttons, &pixels) == RG_OK && pixels && gametic == before + 1);
    uint32_t hash = 1;
    for (unsigned i = 0; i < RG_FRAME_PIXELS; ++i) hash = hash * 31 + pixels[i];
    sequence = sequence * 31 + hash;
    return hash;
}

static void play(void)
{
    uint32_t title = tick(0);
    CHECK(gamestate == GS_DEMOSCREEN && !menuactive);
    CHECK(tick(KEY(RG_START)) != title && menuactive);
    tick(0);
    tick(KEY(RG_START));
    tick(0);
    uint32_t level = tick(KEY(RG_START));
    CHECK(!menuactive && !demoplayback && gamestate == GS_LEVEL && gamemap == 1);
    CHECK(players[0].mo && level != title);
    int x = players[0].mo->x, y = players[0].mo->y;
    for (int i = 0; i < 12; ++i) tick(KEY(RG_UP));
    CHECK(players[0].mo->x != x || players[0].mo->y != y);
    unsigned angle = players[0].mo->angle;
    for (int i = 0; i < 12; ++i) tick(KEY(RG_RIGHT));
    CHECK(players[0].mo->angle != angle && tick(0) != level);
    tick(KEY(RG_A));
    CHECK(players[0].cmd.buttons & BT_ATTACK);
    tick(0);
    CHECK(!(players[0].cmd.buttons & BT_ATTACK));
    tick(KEY(RG_START));
    CHECK(menuactive);
    tick(0);
    tick(KEY(RG_SELECT));
    CHECK(!menuactive);
    CHECK(sequence == 0x1414d064u);  // Four playable skill choices.
    printf("Title, menu, E1M1, movement and resume passed (%u reads)\n", reads);
}

static void maps(void)
{
    for (int map = 1; map <= 9; ++map) {
        G_DeferedInitNew(sk_medium, 1, map);
        tick(0);
        CHECK(gamestate == GS_LEVEL && gamemap == map && players[0].mo);
        for (int i = 0; i < 35; ++i) tick(KEY(RG_LEFT));
    }
    CHECK(sequence == 0xe84eb9d0u);
    // Exercise both remaining placement groups and their arena plans.
    for (int map = 1; map <= 9; ++map) {
        for (int skill = sk_easy; skill <= sk_hard; skill += 2) {
            G_DeferedInitNew(skill, 1, map);
            tick(0);
            CHECK(gamestate == GS_LEVEL && gamemap == map && players[0].mo);
            for (int i = 0; i < 10; ++i) tick(KEY(RG_UP));
        }
    }
    puts("E1M1 through E1M9 loaded and rendered for all three skill groups");
    for (int map = 1; map <= 9; ++map) {
        G_DeferedInitNew(sk_medium, 1, map);
        uint32_t view = tick(0);
        uint32_t overhead = tick(KEY(RG_Y));
        CHECK(automapactive && overhead != view);
        tick(KEY(RG_Y));
        CHECK(automapactive);
        tick(0);
        tick(KEY(RG_START));
        CHECK(menuactive);
        tick(0);
        tick(KEY(RG_SELECT));
        CHECK(!menuactive && automapactive);
        tick(0);
        tick(KEY(RG_Y));
        CHECK(!automapactive);
    }
    puts("Automap toggle, hold and return from menu passed on all maps");
}

static void saves(void)
{
    static uint8_t data[16384];
    CHECK(!rg_save(RG_STATE, data, sizeof data));
    CHECK(!rg_save(RG_SRAM, data, sizeof data));
    CHECK(rg_load(RG_STATE, NULL, 0) == RG_BAD_SAVE);
    unsigned largest = 0;
    for (int map = 1; map <= 9; ++map) {
        for (int skill = sk_baby; skill <= sk_hard; ++skill) {
            G_DeferedInitNew(skill, 1, map);
            tick(0);
            for (int i = 0; i < 13; ++i) tick(KEY(RG_UP));
            tick(0);
            unsigned n = rg_save(RG_STATE, data, sizeof data);
            CHECK(n && n <= sizeof data && !rg_save(RG_STATE, data, n - 1));
            CHECK(!rg_save(RG_SRAM, data, sizeof data));
            if (n > largest) largest = n;
            int x = players[0].mo->x, y = players[0].mo->y, time = leveltime;
            unsigned angle = players[0].mo->angle;
            data[n - 1] ^= 1;
            CHECK(rg_load(RG_STATE, data, n) == RG_BAD_SAVE);
            data[n - 1] ^= 1;
            CHECK(rg_load(RG_STATE, data, n - 1) == RG_BAD_SAVE);
            CHECK(rg_load(RG_SRAM, data, n) == RG_BAD_SAVE);
            CHECK(leveltime == time && players[0].mo->x == x);
            uint32_t replay[10];
            for (int i = 0; i < 10; ++i) replay[i] = tick(KEY(RG_LEFT));
            unsigned after = players[0].mo->angle;
            G_DeferedInitNew(sk_medium, 1, map % 9 + 1);
            tick(0);
            tick(KEY(RG_START));
            CHECK(menuactive && rg_load(RG_STATE, data, n) == RG_OK);
            CHECK(!menuactive && !demoplayback && gamemap == map && gameskill == skill);
            CHECK(leveltime == time && players[0].mo->x == x && players[0].mo->y == y);
            CHECK(players[0].mo->angle == angle);
            for (int i = 0; i < 10; ++i) CHECK(replay[i] == tick(KEY(RG_LEFT)));
            CHECK(players[0].mo->angle == after);
            tick(0);
        }
    }
    printf("State restore passed on all maps and skills (largest %u bytes)\n", largest);
}

static void cold_start(const char *path, int restore)
{
    static uint8_t data[16384];
    FILE *f = fopen(path, restore ? "rb" : "wb");
    CHECK(f);
    if (!restore) {
        G_DeferedInitNew(sk_hard, 1, 6);
        tick(0);
        for (int i = 0; i < 20; ++i) tick(KEY(RG_UP));
        tick(0);
        unsigned n = rg_save(RG_STATE, data, sizeof data);
        CHECK(n && fwrite(data, 1, n, f) == n);
    } else {
        unsigned n = fread(data, 1, sizeof data, f);
        CHECK(n && feof(f) && rg_load(RG_STATE, data, n) == RG_OK);
        CHECK(gamestate == GS_LEVEL && gamemap == 6 && gameskill == sk_hard);
        int before = leveltime;
        for (int i = 0; i < 35; ++i) tick(KEY(RG_RIGHT));
        CHECK(leveltime == before + 35 && !demoplayback);
        G_DeferedInitNew(sk_medium, 1, 1);
        tick(0);
        io_error = 1;
        CHECK(rg_load(RG_STATE, data, n) == RG_ROM_IO);
        CHECK(!rg_save(RG_STATE, data, sizeof data));
        const uint16_t *pixels = NULL;
        CHECK(rg_run(0, &pixels) == RG_ROM_IO);
        puts("E1M6 restored after a fresh launch");
    }
    CHECK(!fclose(f));
}

static void demo(void)
{
    for (int i = 0; i < 300 && !demoplayback; ++i) tick(0);
    CHECK(demoplayback && gamestate == GS_LEVEL);
    uint8_t save[16384];
    CHECK(!rg_save(RG_STATE, save, sizeof save));
    unsigned cold = reads, worst = 0, active = 0, frames = 0;
    for (; frames < 1400 && demoplayback; ++frames) {
        unsigned before = reads;
        tick(0);
        unsigned misses = reads - before;
        if (misses) ++active;
        if (misses > worst) worst = misses;
    }
    CHECK(frames == 1400 && sequence == 0xeac0f079u);
    printf("Demo ran %u ticks with %u page reads across %u ticks (peak %u, startup %u)\n",
           frames, reads - cold, active, worst, cold);
}

int main(int argc, char **argv)
{
    _Alignas(32) static uint8_t workspace[RG_CARTRIDGE_WORKSPACE_CAPACITY];
    CHECK(argc == 3 || argc == 4);
    FILE *f = fopen(argv[1], "rb");
    CHECK(f && !fseek(f, 0, SEEK_END) && ftell(f) > 0);
    size = ftell(f);
    RgHostV3 host = {{.context=f, .read_rom=read_rom}, workspace, sizeof workspace};
    if (!strcmp(argv[2], "bad")) {
        CHECK(rg_open(&host.base, size - 1) == RG_BAD_ROM);
        host.workspace_bytes = sizeof workspace - 1;
        CHECK(rg_open(&host.base, size) == RG_UNSUPPORTED_ROM);
        host.workspace = workspace + 1;
        host.workspace_bytes = sizeof workspace;
        CHECK(rg_open(&host.base, size) == RG_UNSUPPORTED_ROM);
        host.workspace = workspace;
        host.base.read_rom = NULL;
        CHECK(rg_open(&host.base, size) == RG_UNSUPPORTED_ROM);
        host.base.read_rom = read_rom;
        io_error = 1;
        CHECK(rg_open(&host.base, size) == RG_ROM_IO);
        io_error = 0;
        corrupt = 1;
        CHECK(rg_open(&host.base, size) == RG_BAD_ROM);
        corrupt = 0;
        CHECK(rg_open(&host.base, size) == RG_OK);
        G_DeferedInitNew(sk_medium, 1, 6);
        const uint16_t *pixels = NULL;
        corrupt = 1;
        CHECK(rg_run(0, &pixels) == RG_BAD_ROM && !pixels);
        puts("Size, workspace, I/O and CRC checks passed");
    } else {
        CHECK(rg_open(&host.base, size) == RG_OK);
        if (!strcmp(argv[2], "demo")) demo();
        else if (!strcmp(argv[2], "maps")) maps();
        else if (!strcmp(argv[2], "saves")) saves();
        else if (!strcmp(argv[2], "play")) play();
        else if (argc == 4 && !strcmp(argv[2], "write")) cold_start(argv[3], 0);
        else if (argc == 4 && !strcmp(argv[2], "restore")) cold_start(argv[3], 1);
        else CHECK(0);
    }
    fclose(f);
    return 0;
}

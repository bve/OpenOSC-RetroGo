#include "wad.h"
#include "crc32.h"
#include "doomdef.h"
#include "doomstat.h"
#include "d_main.h"
#include "g_game.h"
#include "hud.h"
#include "hu_stuff.h"
#include "m_menu.h"
#include "things.h"
#include <string.h>

// The engine serializes player references as handles and state indices.
// Rebuild static map records from the WAD on load, then restore mutable state.
typedef struct {
    uint32_t crc, wad;
    uint16_t version;
    uint8_t map, skill;
    int start;
    DoomFace face;
    DoomMessage message;
} SaveHeader;

enum { SaveVersion = 1 };
extern boolean advancedemo;
void G_DoNewGame(void);

static uint32_t checksum(const uint8_t *data, uint32_t bytes)
{
    return crc32_buf(data + sizeof(uint32_t), bytes - sizeof(uint32_t));
}

uint32_t doom_save(void *out, uint32_t capacity)
{
    if (!out || !usergame || demoplayback || gamestate != GS_LEVEL ||
        gameaction != ga_nothing || wipegamestate != GS_LEVEL) return 0;

    unsigned arena = M.plan.arena_bytes;
    unsigned bytes = sizeof(SaveHeader) + doom_globals_size() + arena;
    if (bytes > capacity) return 0;
    SaveHeader header = {.wad = DMC_WAD_ID, .version = SaveVersion, .map = gamemap,
                         .skill = gameskill, .start = levelstarttic};
    doom_face_save(&header.face);
    doom_message_save(&header.message);
    uint8_t *dst = out;
    memcpy(dst, &header, sizeof header);
    doom_save_globals(dst + sizeof header);
    memcpy(dst + bytes - arena, O_ARENA_END - arena, arena);
    header.crc = checksum(dst, bytes);
    memcpy(dst, &header, sizeof header);
    return bytes;
}

// The first serialized record is the player. Validate handles before
// the engine converts them back into pointers in the new level arena.
static int valid_player(const uint8_t *src, unsigned pages)
{
    player_t p;
    memcpy(&p, src, sizeof p);
    uintptr_t mo = (uintptr_t)p.mo, attacker = (uintptr_t)p.attacker;
    if (mo < H_OBJ(0) || mo >= H_OBJ(pages) || p.message) return 0;
    if (attacker != H_NONE && attacker != H_DANGLE &&
        (attacker < H_OBJ(0) || attacker >= H_OBJ(pages))) return 0;
    if ((unsigned)p.readyweapon >= NUMWEAPONS ||
        (p.pendingweapon != wp_nochange && (unsigned)p.pendingweapon >= NUMWEAPONS)) return 0;
    for (unsigned i = 0; i < NUMPSPRITES; ++i)
        if ((uintptr_t)p.psprites[i].state > NUMSTATES) return 0;
    return 1;
}

enum RgResult doom_restore(const void *data, uint32_t size)
{
    SaveHeader header;
    if (!data || size < sizeof header) return RG_BAD_SAVE;
    memcpy(&header, data, sizeof header);
    const dmc_plan_t *plan = level_plan(header.map, header.skill);
    if (!plan || plan->arena_bytes > RG_ARENA_BYTES) return RG_BAD_SAVE;
    unsigned arena = plan->arena_bytes;
    if ((unsigned)header.face.index > DMC_UI_STFDEAD0 - DMC_UI_STFST00 ||
        (unsigned)header.message.remaining > HU_MSGTIMEOUT ||
        !memchr(header.message.text, 0, sizeof header.message.text)) return RG_BAD_SAVE;
    if (header.version != SaveVersion || header.wad != DMC_WAD_ID ||
        size != sizeof header + doom_globals_size() + arena ||
        checksum(data, size) != header.crc) return RG_BAD_SAVE;

    const uint8_t *src = data;
    if (!valid_player(src + sizeof header, plan->pages)) return RG_BAD_SAVE;
    menuactive = messageToPrint = advancedemo = false;
    doom_reset_buttons();
    G_DeferedInitNew(header.skill, 1, header.map);
    G_DoNewGame();
    memcpy(O_ARENA_END - arena, src + size - arena, arena);
    doom_load_globals(src + sizeof header);
    levelstarttic = header.start;
    doom_face_load(&header.face);
    doom_message_load(&header.message);
    return RG_OK;
}

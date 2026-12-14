# Doom core architecture

`doom.rgc` is a native ARM build of [DMC100-Doom](https://github.com/ArturBieniek4/DMC100-Doom), a Doom port based on doomgeneric. The engine uses compact object records and a strip renderer to reduce memory usage. The core reads maps, graphics, palettes and demo data from the original Doom 1.9 shareware `DOOM1.WAD`.

## Retro-Go integration

Doom implements version 3 of the [Retro-Go core ABI](../../include/retrogo/core.h) and uses the standard module build and packaging rules. [manifest.json](manifest.json) specifies the file extension, frame dimensions, update period and default button bindings.

The [Retro-Go host](../../src/main.cpp) manages file access, input mapping, pause and resume, frame scheduling and display output. [adapter.c](adapter.c) implements four entry points.

| Entry point | Function |
| --- | --- |
| `rg_open` | Validates the host workspace and WAD size, initializes the page cache and calls `D_DoomMain` to start the engine. |
| `rg_run` | Processes mapped input, advances one game tick with `TryRunTics`, calls `D_Display` and returns a pointer to the framebuffer. |
| `rg_save` | Serializes the current level state into the host snapshot buffer. |
| `rg_load` | Validates the snapshot, initializes the saved map and restores game state. |

The host schedules `rg_run` at a target rate of 35 Hz. [input.c](input.c) translates changes in the mapped actions into Doom key events. With the default bindings, tapping **MENU** triggers the A action, which maps to fire during gameplay and confirm in menus. Holding **MENU** pauses Retro-Go.

## Engine patches

The build rules in [module.mk](module.mk) invoke [prepare.py](prepare.py), which applies [engine.patch](engine.patch) to a temporary copy of the pinned DMC100-Doom sources.

| Upstream files | Modification |
| --- | --- |
| `d_main.c` | Removes the continuous game loop so control returns to Retro-Go after initialization. |
| `rec.c`, `fetch.c`, `r_data.c` | Replaces the upstream data pack readers with the core's level loader and WAD graphics routines. |
| `things.h` | Defines the upper bound of the level arena using a fixed buffer in the core. |
| `fe_glue.c`, `m_menu.c` | Enables low-detail rendering and limits the menu to New Game and the four supported difficulty settings. |
| `fetch.h` | Increases the cache for decoded floor and ceiling textures to ten slots. |
| `g_save.c` | Exposes the engine's serialization routines independently of its flash storage driver. |
| `st_stuff.c`, `hu_stuff.c` | Preserves status bar animation and active messages across a save and restore. |
| `g_game.c` | Replaces a formatted message with a constant string to avoid linking formatted I/O routines. |

The core links the menu, intermission and finale code statically. [platform.c](platform.c) dispatches calls to these routines and provides stubs for audio and the upstream save menu.

## WAD indexing and level loading

During the build, [prepare.py](prepare.py) verifies the SHA-256 checksum of the Doom 1.9 shareware WAD and copies it unchanged to the output directory. [wad_index.py](wad_index.py) reads that WAD and the pinned doomgeneric tables to generate resource identifiers, object definitions, level memory plans and page checksums. These tables are compiled into `doom.rgc`.

At launch, the core validates the file size and `IWAD` signature. [storage.c](storage.c) reads the WAD directory to resolve file offsets and sizes. [graphics.c](graphics.c) loads the lighting table (`COLORMAP`) and reads the texture layers from `TEXTURE1`. Pixel data remains in the WAD until requested.

For each level, `P_SetupLevel` calls `map_load` in [level.c](level.c). The loader converts the geometry and BSP tree into engine records, copies collision and visibility data, and indexes spawn locations by cell and sector. The engine allocates mutable state for actors, doors and lights according to the map and skill group.

## Memory layout

| Region | Use |
| --- | --- |
| 512 KiB core region | Code, tables, game state, a 170 KiB level buffer, 16 KiB of renderer working memory and a 150 KiB framebuffer |
| 128 KiB host workspace | WAD cache |
| 192 KiB host snapshot buffer | Save and load operations |

Like the [Mega Drive core](../md/adapter.c), Doom uses the ABI 3 workspace for file caching. After loading a level, Doom also allocates unused space in the level buffer to the cache. Total cache capacity ranges from 154 KiB on E1M6 to 245 KiB on E1M1.

On a cache miss, the core reads a 4 KiB page through `read_rom` and verifies its CRC32. The cache tracks usage in 1 KiB blocks so it can evict unused portions of a page independently.

## Save states

[save.c](save.c) stores the player, engine globals, HUD state and level arena. The engine encodes player references as object handles and state indices. On load, the core checks the format version, WAD identifier, size and checksum before rebuilding the level from the WAD. It then restores the mutable state and resets the tick scheduler. Retro-Go manages the save files.

## Graphics and rendering

The renderer draws the 160 × 200 game view in vertical strips. [video.c](video.c) converts palette indices to RGB565 and duplicates each column horizontally. The message line and status bar occupy the lower 40 rows of the 320 × 240 framebuffer.

[automap.c](automap.c) draws discovered lines and the player's heading directly into the upper 320 × 200 pixels. It uses the engine's existing visibility flags and sector heights.

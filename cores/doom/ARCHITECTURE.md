# Doom core architecture

`doom.rgc` is a native ARM build of [DMC100-Doom](https://github.com/ArturBieniek4/DMC100-Doom), a Doom port based on doomgeneric. The engine uses compact object records and a strip renderer to reduce memory usage. The core reads maps, graphics, palettes and demo data from the original Doom 1.9 shareware `DOOM1.WAD`.

## Retro-Go integration

Doom implements version 3 of the [Retro-Go core ABI](../../include/retrogo/core.h) and uses the standard module build and packaging rules. [manifest.json](manifest.json) specifies the file extension, frame dimensions, update period and default button bindings.

The [Retro-Go host](../../src/main.cpp) manages file access, input mapping, pause and resume, frame scheduling and display output. [adapter.c](adapter.c) implements the two core entry points.

| Entry point | Function |
| --- | --- |
| `rg_open` | Validates the host workspace and WAD size, initializes the page cache and calls `D_DoomMain` to start the engine. |
| `rg_run` | Processes mapped input, advances one game tick with `TryRunTics`, calls `D_Display` and returns a pointer to the framebuffer. |

The host schedules `rg_run` at a target rate of 35 Hz. [input.c](input.c) translates changes in the mapped actions into Doom key events. With the default bindings, tapping **MENU** triggers the A action, which maps to fire during gameplay and confirm in menus. Holding **MENU** pauses Retro-Go.

## Engine patches

The build rules in [module.mk](module.mk) invoke [prepare.py](prepare.py), which applies [engine.patch](engine.patch) to a temporary copy of the pinned DMC100-Doom sources.

| Upstream files | Modification |
| --- | --- |
| `d_main.c` | Removes the continuous game loop so control returns to Retro-Go after initialization. |
| `rec.c`, `fetch.c`, `r_data.c` | Replaces the upstream data pack readers with the core's level loader and WAD graphics routines. |
| `things.h` | Defines the upper bound of the level arena using a fixed buffer in the core. |
| `fe_glue.c`, `m_menu.c` | Enables low-detail rendering, disables the automap and restricts the main menu to New Game. |
| `g_game.c` | Replaces a formatted message with a constant string to avoid linking formatted I/O routines. |

The core links the menu, intermission and finale code statically. [platform.c](platform.c) dispatches calls to these routines and provides stubs for audio and save operations.

## WAD indexing and level loading

At build time, `prepare.py` verifies the WAD's SHA-256 checksum. [wad_index.py](wad_index.py) uses DMC100-Doom's tools to extract engine tables from doomgeneric and generate the WAD index. The index contains file offsets and texture definitions specific to the shareware WAD. The build embeds the index, per-page checksums and memory plans for each map and skill group in `doom.rgc`. The WAD remains unchanged.

During initialization, the core verifies the `IWAD` signature and loads the lighting table (`COLORMAP`). [storage.c](storage.c) reads 4 KiB pages through the host's `read_rom` callback and verifies the CRC32 of each page on a cache miss.

For each level, `P_SetupLevel` calls `map_load` in [level.c](level.c). The loader converts the map geometry and BSP tree into engine records, copies collision and visibility data, and indexes spawn locations by cell and sector. The engine uses the selected memory plan to allocate space for actors, doors and lights in the level arena.

## Memory layout

Doom and the [Mega Drive core](../md/adapter.c) both use the ABI 3 workspace for file caching. Doom also stores level records in the workspace. Since Doom has no save or load entry points, Retro-Go provides its snapshot buffer as the workspace.

| Memory region | Allocation |
| --- | --- |
| 512 KiB core region | Code, tables, game state, 16 KiB of renderer working memory, a 150 KiB framebuffer and 44 WAD cache pages |
| 192 KiB host workspace | Level records at the start of the buffer and additional WAD cache pages at the end |

Before loading a level, the core releases all cache pages in the workspace. After loading, it allocates one cache page for every 4 KiB of unused workspace. Total cache capacity varies by map, from 54 pages on E1M6 to 78 on E1M1.

## Graphics and rendering

In [graphics.c](graphics.c), `img_read` maps engine offsets to level records, compiled directories or the `DEMO1` stream. To retrieve wall and sprite columns on demand, the graphics routines pass file offsets directly to `wad_read`.

The renderer draws the 160 × 200 game view in vertical strips. [video.c](video.c) converts palette indices to RGB565 and duplicates each column horizontally to produce a 320 × 200 image. The message line and status bar occupy the lower 40 rows of the 320 × 240 framebuffer. The framebuffer retains unchanged regions between ticks.

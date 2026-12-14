# OpenOSC-RetroGo

My nephew loves playing with my scopemeter, so I put together this build to give him a few retro games to try. It's just a little side project for fun.

The build combines OpenOSC and Retro-Go for the ZT703S and ZT706S. It installs through stock OpenOSC Recovery and loads emulator cores from the scopemeter's FAT volume.

| At power-on | Opens |
| --- | --- |
| No key held | OpenOSC |
| **F4** | Retro-Go |
| **F2** | OpenOSC Recovery. F2 also takes priority if both keys are held. |

## Install

Use the `.osc` file for your model (`openosc-retro-go-zt703s.osc` or `openosc-retro-go-zt706s.osc`) and the `.rgc` modules for the systems you want to play. Each release also includes [Doom 1.9 shareware](cores/doom/README.md) as `doom.rgc` and `DOOM1.WAD`. Use the Recovery bootloader for your model from the matching OpenOSC release.

1. Boot with **F2**. Copy the matching `.osc` to `/openosc/UPDATE` on the scopemeter's USB drive and eject it.
2. Choose **Update Firmware** in Recovery, check the target model, and confirm. The package updates both OpenOSC and Retro-Go.
3. Stay in Recovery when prompted to start the application. On older Recovery versions, press **F4** to return to the menu. Reconnect the drive and copy the `.rgc` modules to `/openosc/games/cores`, ROMs to `/openosc/games/roms`, and any required BIOS files to `/openosc/games/bios`. You can create the directories on your computer. Retro-Go also creates them on its first launch.
4. Eject the drive and restart with **F4** held until the library appears. Release it, select a ROM with the directional keys, and press **F1** to play.

If the library finds multiple emulators for a file, use **Up/Down** and **F1** to choose one.

## Supported cores

| Module | Systems | Game images |
| --- | --- | --- |
| `a2600.rgc` | Atari 2600 | `.a26`, `.a2600` |
| `a7800.rgc` | Atari 7800 | `.a78`, `.a7800` |
| `cpc.rgc` | Amstrad CPC6128 | `.dsk` |
| `doom.rgc` | [Doom 1.9 shareware, Episode 1](cores/doom/README.md) | `DOOM1.WAD` |
| `fceumm.rgc` | NES (FCEUmm) | `.nes` |
| `gb.rgc` | Game Boy and Game Boy Color (GnuBoy) | `.gb`, `.gbc` |
| `gw.rgc` | Game & Watch LCD | `.gw` |
| `md.rgc` | Mega Drive and Genesis | `.md`, `.gen` |
| `msx.rgc` | MSX, MSX2, and MSX2+ | `.msx`, `.mx2`, `.mxp`, `.dsk` |
| `nes.rgc` | NES (Nofrendo) | `.nes` |
| `pce.rgc` | PC Engine and TurboGrafx-16 | `.pce` |
| `sms.rgc` | Master System, Game Gear, SG-1000, and ColecoVision | `.sms`, `.gg`, `.sg`, `.col` |
| `tama.rgc` | Tamagotchi P1 | `.tama` |
| `tgbdual.rgc` | Game Boy and Game Boy Color (TGB Dual) | `.gb`, `.gbc` |
| `videopac.rgc` | Videopac and Odyssey² | `.o2`, `.videopac` |
| `wsv.rgc` | Watara Supervision | `.wsv`, `.sv` |

Place any required BIOS files under `/openosc/games/bios`.

| System | Required files |
| --- | --- |
| Amstrad CPC6128 | `cpc6128-os.rom`, `cpc6128-basic.rom`, `amsdos.rom` (16 KiB each) |
| ColecoVision | `colecovision.rom` (8 KiB) |
| MSX | `msx.rom` (32 KiB) |
| MSX2 | `msx2.rom` (32 KiB), `msx2-ext.rom` (16 KiB), and `msx-disk.rom` (16 KiB) for disks |
| MSX2+ | `msx2plus.rom` (32 KiB) and `msx2plus-ext.rom` (16 KiB) |
| Videopac and Odyssey² | `odyssey2.rom` (1 KiB) and `odyssey2-vdc.bin` (512 bytes) |
| Philips Videopac+ | A compatible G7400 BIOS as `odyssey2.rom`, plus `odyssey2-vdc.bin` and `videopac-vpp.bin` (2.5 KiB) |

## Play and save

The emulator cores use the directional pad for movement, F1/F2 for Start/Select and F3/F4 for A/B where supported. On Mega Drive and Genesis, F1/F2 are C/Start. In Retro-Go menus, **F1** or **MENU** confirms and **F2** goes back or cancels.

During play, **hold MENU for half a second** to pause. In Doom, **F3** toggles the automap and a **MENU** tap fires by default. The other cores leave the MENU tap unbound. If assigned, a tap triggers once on release. Holding MENU to pause never triggers the assigned action.

Open **Controls / Button mapping** from the pause menu or press **F3** in the library or core list. Mappings are saved per core.

1. Select an action and press **F1** or **MENU** to edit.
2. Press the button you want to use. You can also choose **AUTO**, **HOLD**, **MODE** or **MENU**.
3. Review the change. Press **F1** or **MENU** to save, or **F2** to cancel.

If the button is in use, the actions swap buttons. If the selected action was unbound, the other action becomes unbound. On the action list, **F3** clears one binding and **F4** restores all defaults for that core.

Press **F2** in the library or select **Settings** in the pause menu to adjust the display or CPU clock. Under **Brightness**, use Left and Right to preview levels from 10% to 100% and **MENU** to save your choice. The menu header shows the estimated battery charge and voltage.

Under **CPU clock**, choose 200, 280, 340, or 360 MHz and press **MENU** to apply the speed until the next restart. The 340 and 360 MHz settings are experimental overclocks. Retro-Go starts at 200 MHz after a restart.

Cores with battery-backed SRAM load it when you open a game. Use **Save cartridge** to save it on demand. Retro-Go also saves it when exiting a game and every 90 seconds during play. **Save state** and **Load state** handle emulator snapshots on cores that provide them. Saves and mappings live under `/openosc/games/saves` and `/openosc/games/controls`. Choose **Back to OpenOSC** in the pause menu or press F4 in the library to restart into OpenOSC.

Hold the power button for two seconds to shut down from a game or menu. Retro-Go saves cartridge data and flushes storage before switching off.

Audio output is disabled.

## Build locally

Use Linux with Git, GNU Make, Python 3.9 or later, PlatformIO, Clang, LLVM and a checkout of [OpenOSC](https://github.com/bve/OpenOSC).

```sh
make OPENOSC=../OpenOSC
```

The build compares the local OpenOSC `main` against `origin/main`. It selects local `main` if it contains the remote tip and selects the remote tip otherwise. To pin the source, set `OPENOSC_REF` to a local tag or commit. PlatformIO installs the ARM toolchain selected by OpenOSC. Set `ARM_PREFIX` to use another installation.

On OpenOSC versions with release language profiles, the combined build defaults to English to fit both applications in flash. Set `OPENOSC_RELEASE_LANGUAGE` to a supported locale to build with English plus that language.

The first build downloads the Doom engine sources and verifies the original shareware WAD. Both firmware packages, all cores, `DOOM1.WAD`, build provenance and checksums go to `build/combined/dist`. Use `make PROFILE=1` for an instrumented build under `build/profile/combined`.

## Automated releases

GitHub Actions checks for new stable OpenOSC releases every 10 minutes and when build sources, the release workflow, or `VERSION` change on `main`. It builds both board packages using the English release profile when available, tests Doom and verifies the checksums before publishing the firmware, cores, shareware WAD and source code. [Release workflow](.github/workflows/release.yml)

## Licenses

See the [license and component notices](LICENSES/README.md).

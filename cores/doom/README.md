# Doom

Play Episode 1 on the ZT703S and ZT706S. The core supports only the original Doom 1.9 shareware `DOOM1.WAD` (4,196,020 bytes).

## Install

[Install Retro-Go](../../README.md#install) for your model. Download these two files from the same release. With the meter in Recovery (**F2** at power-on), copy them to the USB drive.

| File | Destination |
| --- | --- |
| `doom.rgc` | `/openosc/games/cores/doom.rgc` |
| `DOOM1.WAD` | `/openosc/games/roms/DOOM1.WAD` |

1. Eject the drive and restart with **F4** held until the library appears.
2. Select `DOOM1.WAD` and press **F1** to launch.
3. At the title screen, press **F1** to open the menu and **F1** again to select **New Game**. Choose a difficulty with **Up/Down** and press **F1** to start.

The core supports the first four difficulty settings. Audio and Nightmare mode are unavailable.

## Default Controls

| Default button | In Doom | Button mapping |
| --- | --- | --- |
| Up / Down | Move forward / backward | Up / Down |
| Left / Right | Turn left / right | Left / Right |
| AUTO / HOLD | Strafe left / right | L / R |
| F1 | Open the game menu or confirm | Start |
| F2 | Use or go back | Select |
| F3 | Toggle the automap | Y |
| F4 | Hold to run or go back | B |
| Tap MENU | Fire once on release or confirm | A |
| MODE | Cycle weapons | X |

Hold **MENU** for half a second to pause Retro-Go without triggering the tap action.

The automap follows the player and shows explored areas with north at the top. Gameplay continues while the map is open.

## Save and load

During a level, hold **MENU** and select **Save state**. Each save replaces the previous state for that WAD. To continue after restarting, launch the same WAD, hold **MENU** at the title screen and select **Load state**, then **Resume**.

Doom uses manual save states. **Save cartridge** and automatic cartridge saves do not apply.

## Build

The [standard build](../../README.md#build-locally) includes `doom.rgc` and `DOOM1.WAD` in `build/combined/dist`. The first build downloads the engine sources and the WAD, then verifies the WAD checksum.

To build only Doom, run `make doom` from the repository root with the ARM toolchain, Clang and LLVM installed. On Ubuntu, install Clang and LLVM with `sudo apt install clang llvm`. Both output files go to `build/dist`. To use an existing WAD, run `make doom IWAD=/path/to/DOOM1.WAD`.

To rebuild from a release, extract `sources.tar.gz` and place `DOOM1.WAD` alongside the extracted directories. Run these commands from their parent directory.

```sh
cd OpenOSC-RetroGo
make doom DMC_DIR=../DMC100-Doom IWAD=../DOOM1.WAD
```

See the [core architecture](ARCHITECTURE.md), [shareware license](../../LICENSES/DOOM1.txt) and [engine notices](../../LICENSES/README.md).

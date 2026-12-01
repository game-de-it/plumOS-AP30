<!-- SPDX-License-Identifier: MIT -->
<!-- SPDX-FileCopyrightText: 2026 plumOS-AP30 contributors -->
# plumOS-AP30

[日本語](README.ja.md)

plumOS-AP30 is community firmware for the **HIDIZS AP30 Music Boy**. It combines local music playback with Game Boy, Game Boy Color, Game Gear, and Famicom / NES emulation. Move a pixel character between blocks on Home, then press A to jump and open the selected menu.

![plumOS-AP30 Home with Music, Games, Bluetooth, Equaliser, and Settings blocks](docs/img/plumos-v0.1/home.png)

| Guide | What it covers |
| --- | --- |
| [User manual](docs/user-guide.md) | Illustrated instructions for controls, music, games and saves, Bluetooth, Equaliser, USB file transfers, and every Settings item |
| [Install, update, and recover](docs/install.md) | Backing up the original firmware, applying an IMG, and restoring stock firmware through the loader |
| [Licensing and credits](docs/licensing.md) | MIT-licensed plumOS-AP30 contributions, the base firmware, and third-party components |

## Release 0.1.0

[Download v0.1.0 and its SHA-256](https://github.com/game-de-it/plumOS-AP30/releases/tag/v0.1.0)

- Browse by artist, album, song, genre, or directory. Play the tracks in one folder, shuffle the library, or play favourites. Embedded JPEG covers are supported.
- Play GB, GBC, GG, and FC / NES games from microSD. Each emulator has a dial-button pause menu with cartridge saves and a separate manual save state per game. The FC / NES core registers [88 mapper IDs](firmware/third_party/nofrendo/README.ap30.md).
- Pick **Night signs**, **Brick board**, or **Workshop** for the submenu layout and colours. Home keeps its pixel-art layout.

> This firmware writes to the player’s internal storage and has been tested on a limited number of units, including one updated to stock V1.8.3. An interrupted write or a hardware mismatch can leave the player unable to start. Make a stock backup before trying it and follow the [installation guide](docs/install.md).

## Build and simulator

To build the release configuration, use CMake 3.25 or later, Ninja, Python 3 with Pillow, Arm GNU Toolchain with Newlib, and Clang. Version 0.1.0 was built with Arm GNU Toolchain 14.2.Rel1 and Apple Clang 21. Run these commands from the repository root.

```bash
cmake -S firmware --preset fw -DAP30_RELEASE_VERSION=0.1.0 \
  -DEMU_FAST_CLOCK=ON \
  -DEMU_COMPILER_LAUNCHER="$PWD/tools/clang_emu_core.sh"
cmake --build build/fw --target pack_player
```

The build writes `build/fw/pack_player.img`. The compiler launcher uses `clang` from your PATH or the executable named by `AP30_CLANG`. To explore the interface using the separate host build:

```bash
cmake --preset host
cmake --build build/host --target ap30-sim
./build/host/ap30-sim --window
```

The simulator maps the arrow keys to the D-pad, X to A, Z to B, Enter to Start, Backspace to Select, and +/− to dial rotation. Its Bluetooth module is simulated, and console games run on the AP30. The interactive build needs SDL2 development libraries. `tools/check.sh` runs the host and firmware checks.

| Path | Contents |
| --- | --- |
| [firmware/](firmware/) | Board and boot code, media services, UI, applications, and host simulator |
| [firmware/third_party/](firmware/third_party/) | Vendored libraries and their licence notices |
| [tools/](tools/) | IMG builder, loader-mode USB tools, and tests |
| [docs/PROVENANCE.md](docs/PROVENANCE.md) | Source provenance carried over from alternateAP30firmware |

The firmware is based on **alternateAP30firmware**, which also ports parts of **echo-mini-newfw**. The combined firmware is distributed under GPL-3.0-or-later. Identified original plumOS-AP30 contributions are available under MIT. [Licensing and credits](docs/licensing.md)

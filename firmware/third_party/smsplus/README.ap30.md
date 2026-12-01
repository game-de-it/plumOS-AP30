# AP30 Game Gear port

The video display processor, renderer and controller I/O come from the SMS
Plus component of [retro-go at 4ced120669750ca7228fd0414211430c1d923166](https://github.com/ducalex/retro-go/tree/4ced120669750ca7228fd0414211430c1d923166/retro-core/components/smsplus).
The CPU comes from [redcode/Z80 at c3396169d5228485b822feb43449c032f3b1a728](https://github.com/redcode/Z80/tree/c3396169d5228485b822feb43449c032f3b1a728).
The license files and credits are included in their respective directories.

The AP30 integration provides split cartridge storage across the processor RAM
banks, Sega and known native Game Gear Codemasters cartridge mapping, SN76489
stereo audio and a per-scanline RGB565 conversion. It runs native Game Gear
cartridges up to 512 KiB. BIOS, link-cable play, and SMS compatibility mode are outside the current
implementation. Save states are available through the emulator menu.

Place `.gg` files in `/ROMS/GG` or `/ROMS` on the microSD card and open them
from Games. The AP30 B and A buttons are Game Gear 1 and 2 respectively.
Use the Start key for the Game Gear Start button. Turn the wheel to set the
volume and briefly press its button to open the emulator menu. The menu
provides cartridge saves, manual save states, restart, and return to Games.
See the [user manual](../../../docs/user-guide.md#games) for the controls.

To measure a batch, set `GG_BENCH_FRAMES` to a positive frame count, build
`pack_gg_bench` and populate `/ROMS/GG` with the test cartridges. The benchmark
plays up to eight ROMs for that number of frames and returns to USB Loader
mode with a timing and PCM log.

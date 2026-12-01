Nofrendo from retro-go commit 4ced120669750ca7228fd0414211430c1d923166.

Upstream: https://github.com/ducalex/retro-go/tree/4ced120669750ca7228fd0414211430c1d923166/retro-core/components/nofrendo

This port uses a fixed-memory, NTSC iNES cartridge path. The AP30 application owns file loading, video output, PCM production and playback scheduling. The vendored source retains the original license notices.

The cartridge loader registers 88 mapper IDs:

    0, 1, 2, 3, 4, 5, 7, 9, 10, 11, 13, 15, 16, 18, 19, 21, 22, 23, 24,
    25, 26, 30, 32, 33, 34, 38, 40, 41, 42, 46, 47, 50, 64, 65, 66, 67,
    68, 69, 70, 71, 72, 73, 75, 76, 77, 78, 79, 80, 82, 85, 87, 88, 89,
    93, 94, 97, 112, 113, 118, 119, 132, 133, 136, 140, 143, 146, 147,
    148, 150, 152, 156, 160, 162, 163, 180, 184, 185, 193, 206, 216,
    228, 229, 231, 232, 240, 241, 243, 244

Mapper 26 uses the mapper 24 VRC6 implementation with the register-address lines
exchanged. Mapper 19 retains the upstream Namco 163 audio implementation.
Mapper 5 support uses the upstream MMC5 banking and PPU implementation, which
does not implement its expansion audio. Board variants with unsupported NES 2.0
submapper values, FDS and NSF require additional handling. The loader must fit
the PRG, CHR and any extra cartridge RAM in the available on-device memory.

Mapper 69 implements FME-7 banking and IRQs and mixes Sunsoft 5B audio
using the CPU-cycle timestamps of register writes. Mapper 118 shares this
port's existing MMC3 scanline IRQ model and adds TxSROM nametable selection.
Mappers 47 and 119 share that IRQ model. 47 supports the multicart's outer
latch and 119 switches between CHR-ROM and CHR-RAM per pattern page.
Mapper 77 also uses mixed CHR memory, and mapper 13 uses 16 KiB of CHR-RAM.

For an on-device batch, configure `NES_BENCH_BATCH=ON` and set
`NES_BENCH_FRAMES` to a positive frame count. Build `pack_nes_bench`.
The benchmark enumerates up to 32 .nes files in `/ROMS/AP30Test` on the SD card
(the folder name is configurable through `NES_BENCH_DIR`),
measures each cartridge with scripted input in Fit, logs the individual
results, then returns to the USB loader.

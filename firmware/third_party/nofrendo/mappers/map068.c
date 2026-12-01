/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "nes/nes.h"

static uint8 nametable[2], mirroring;
static const ppu_mirror_t mirror_modes[] = {
    PPU_MIRROR_VERT, PPU_MIRROR_HORI, PPU_MIRROR_SCR0, PPU_MIRROR_SCR1,
};

static void sync_nametables(void)
{
    static const uint8 slots[4][4] = {
        {0, 1, 0, 1}, {0, 0, 1, 1}, {0, 0, 0, 0}, {1, 1, 1, 1},
    };
    unsigned mode = mirroring & 3;
    nes_t *nes = nes_getptr();
    nes->ppu->nametable_rom = (mirroring & 0x10) && nes->cart->chr_rom_banks;
    if (!nes->ppu->nametable_rom) {
        ppu_setmirroring(mirror_modes[mode]);
        return;
    }
    for (unsigned i = 0; i < 4; i++)
        mmc_bankchr(1, 0x2000 + i * 0x400, nametable[slots[mode][i]] | 0x80, CHR_ROM);
}

static void map_write(uint32 address, uint8 value)
{
    unsigned reg = address >> 12;
    if (reg < 12) {
        mmc_bankvrom(2, (reg - 8) * 0x800, value);
    } else if (reg < 15) {
        if (reg < 14)
            nametable[reg - 12] = value;
        else
            mirroring = value;
        sync_nametables();
    } else {
        mmc_bankrom(16, 0x8000, value & 7);
        if (value & 16)
            mmc_bankprg(8, 0x6000, 0, PRG_RAM);
        else
            for (unsigned p = 0x6000; p < 0x8000; p += MEM_PAGESIZE)
                mem_setpage(p >> MEM_PAGESHIFT, MEM_PAGE_NOT_MAPPED);
    }
}

static void map_init(rom_t *cart)
{
    (void)cart;
    nametable[0] = nametable[1] = mirroring = 0;
    map_write(0xf000, 0);
    sync_nametables();
}

mapintf_t map68_intf = {
    .number = 68, .name = "Sunsoft-4", .init = map_init,
    .mem_write = {{0x8000, 0xffff, map_write}},
};

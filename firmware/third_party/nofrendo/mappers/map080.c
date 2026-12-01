/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "nes/nes.h"

static bool ram_enabled;

static uint8 ram_read(uint32 address)
{
    return ram_enabled ? nes_getptr()->cart->prg_ram[address & 0x7f] : 0xff;
}

static void ram_write(uint32 address, uint8 value)
{
    if (ram_enabled)
        nes_getptr()->cart->prg_ram[address & 0x7f] = value;
}

static void map_write(uint32 address, uint8 value)
{
    unsigned reg = address & 15;
    if (reg < 2)
        mmc_bankvrom(2, reg * 0x800, value >> 1);
    else if (reg < 6)
        mmc_bankvrom(1, 0x1000 + (reg - 2) * 0x400, value);
    else if (reg == 6 || reg == 7)
        ppu_setmirroring(value & 1 ? PPU_MIRROR_VERT : PPU_MIRROR_HORI);
    else if (reg < 10)
        ram_enabled = value == 0xa3;
    else
        mmc_bankrom(8, 0x8000 + ((reg - 10) >> 1) * 0x2000, value & 0x3f);
}

static void map_init(rom_t *cart)
{
    (void)cart;
    ram_enabled = false;
    mmc_bankrom(8, 0x8000, 0);
    mmc_bankrom(8, 0xa000, 0);
    mmc_bankrom(8, 0xc000, 0);
    for (unsigned p = 0x6000; p < 0x8000; p += MEM_PAGESIZE)
        mem_setpage(p >> MEM_PAGESHIFT, MEM_PAGE_NOT_MAPPED);
}

mapintf_t map80_intf = {
    .number = 80, .name = "Taito X1-005", .init = map_init,
    .mem_read = {{0x7f00, 0x7fff, ram_read}},
    .mem_write = {{0x7ef0, 0x7eff, map_write}, {0x7f00, 0x7fff, ram_write}},
};

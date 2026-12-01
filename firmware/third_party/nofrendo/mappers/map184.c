/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "nes/nes.h"

/* Sunsoft-1: the upper CHR bank always has bit 2 set. */
static void write_chr(uint32 address, uint8 value)
{
    (void)address;
    mmc_bankvrom(4, 0x0000, value & 7);
    mmc_bankvrom(4, 0x1000, 4 | ((value >> 4) & 3));
}

static void map_init(rom_t *cart)
{
    (void)cart;
    write_chr(0, 0);
}

mapintf_t map184_intf = {
    .number = 184, .name = "Sunsoft-1", .init = map_init,
    .mem_write = {{0x6000, 0x7fff, write_chr}},
};

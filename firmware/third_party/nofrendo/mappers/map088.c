/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "nes/nes.h"

static uint8 reg;

static void select_bank(unsigned index, uint8 value)
{
    if (index < 2)
        mmc_bankvrom(2, index * 0x800, (value & 0x3e) >> 1);
    else if (index < 6)
        mmc_bankvrom(1, 0x1000 + (index - 2) * 0x400, (value & 0x3f) | 0x40);
    else
        mmc_bankrom(8, 0x8000 + (index - 6) * 0x2000, value & 0x0f);
}

static void map_write(uint32 address, uint8 value)
{
    if (address & 1)
        select_bank(reg, value);
    else
        reg = value & 7;
}

static void map_init(rom_t *cart)
{
    (void)cart;
    reg = 0;
    for (unsigned i = 0; i < 8; i++)
        select_bank(i, 0);
}

mapintf_t map88_intf = {
    .number = 88, .name = "Namco 118/3425", .init = map_init,
    .mem_write = {{0x8000, 0xffff, map_write}},
};

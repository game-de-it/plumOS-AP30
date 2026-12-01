/*
** Nofrendo (c) 1998-2000 Matthew Conte (matt@conte.com)
**
**
** This program is free software; you can redistribute it and/or
** modify it under the terms of version 2 of the GNU Library General
** Public License as published by the Free Software Foundation.
**
** This program is distributed in the hope that it will be useful,
** but WITHOUT ANY WARRANTY; without even the implied warranty of
** MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
** Library General Public License for more details.  To obtain a
** copy of the GNU Library General Public License, write to the Free
** Software Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
**
** Any permitted reproduction of these routines, in whole or in part,
** must bear this legend.
**
**
** map004.c: MMC3 mapper interface
**
*/

#include "nes/nes.h"

static struct
{
    uint8 counter;
    uint8 latch;
    uint8 enabled;
} irq;

static uint32 reg8000;
static uint16 vrombase;
static bool fourscreen;


static void map_write(uint32 address, uint8 value)
{
    switch (address & 0xE001)
    {
    case 0x8000:
        reg8000 = value;
        vrombase = (value & 0x80) ? 0x1000 : 0x0000;
        mmc_bankrom(8, (value & 0x40) ? 0x8000 : 0xC000, -2);
        break;

    case 0x8001:
        switch (reg8000 & 0x07)
        {
        case 0:
            value &= 0xFE;
            mmc_bankvrom(1, vrombase ^ 0x0000, value);
            mmc_bankvrom(1, vrombase ^ 0x0400, value + 1);
            break;

        case 1:
            value &= 0xFE;
            mmc_bankvrom(1, vrombase ^ 0x0800, value);
            mmc_bankvrom(1, vrombase ^ 0x0C00, value + 1);
            break;

        case 2:
            mmc_bankvrom(1, vrombase ^ 0x1000, value);
            break;

        case 3:
            mmc_bankvrom(1, vrombase ^ 0x1400, value);
            break;

        case 4:
            mmc_bankvrom(1, vrombase ^ 0x1800, value);
            break;

        case 5:
            mmc_bankvrom(1, vrombase ^ 0x1C00, value);
            break;

        case 6:
            mmc_bankrom(8, (reg8000 & 0x40) ? 0xC000 : 0x8000, value);
            break;

        case 7:
            mmc_bankrom(8, 0xA000, value);
            break;
        }
        break;

    case 0xA000:
        if (fourscreen)
            ppu_setmirroring(PPU_MIRROR_FOUR);
        else if (value & 1)
            ppu_setmirroring(PPU_MIRROR_HORI);
        else
            ppu_setmirroring(PPU_MIRROR_VERT);
        break;

    case 0xA001:
        /* Save RAM enable / disable */
        /* Messes up Startropics I/II if implemented -- bah */
        break;

    case 0xC000:
        irq.latch = value; //  - 1
        break;

    case 0xC001:
        irq.counter = 0; // Trigger reload
        break;

    case 0xE000:
        irq.enabled = false;
        break;

    case 0xE001:
        irq.enabled = true;
        break;

    default:
        MESSAGE_DEBUG("map004: unhandled write: address=%p, value=0x%x\n", (void*)address, value);
        break;
    }
}

static void map_hblank(nes_t *nes)
{
    if (nes->scanline > 240)
        return;

    if (!ppu_enabled())
        return;

    if (irq.counter == 0)
        irq.counter = irq.latch;
    else
        irq.counter--;

    if (irq.enabled && irq.counter == 0)
        nes6502_irq();
}

static void map_getstate(uint8 *state)
{
    state[0] = irq.counter;
    state[1] = irq.latch;
    state[2] = irq.enabled;
    state[3] = reg8000;
}

static void map_setstate(uint8 *state)
{
    irq.counter =state[0];
    irq.latch = state[1];
    irq.enabled = state[2];
    map_write(0x8000, state[3]);
}

static void map_init(rom_t *cart)
{
    irq.enabled = irq.counter = irq.latch = 0;
    reg8000 = vrombase = 0;
    fourscreen = cart->fourscreen;


}


mapintf_t map4_intf =
{
    .number     = 4,
    .name       = "MMC3",
    .init       = map_init,
    .vblank     = NULL,
    .hblank     = map_hblank,
    .get_state  = map_getstate,
    .set_state  = map_setstate,
    .mem_read   = {},
    .mem_write  = {
        { 0x8000, 0xFFFF, map_write }
    },
};

/* TxSROM routes the CHR bank's A17 bit to CIRAM instead of the CHR chip. */
static uint8 txs_bank[8];

static void txs_map_banks(void)
{
    unsigned half = reg8000 & 0x80 ? 4 : 0;
    for (unsigned page = 0; page < 8; page++) {
        unsigned slot = page ^ half;
        uint8 bank = slot < 4 ? (txs_bank[slot >> 1] & 0xfe) | (slot & 1) : txs_bank[slot - 2];
        mmc_bankvrom(1, page * 0x400, bank & 0x7f);
        if (page < 4)
            ppu_setnametable(page, bank >> 7);
    }
    unsigned swap = reg8000 & 0x40 ? 0x4000 : 0;
    mmc_bankrom(8, 0x8000 ^ swap, txs_bank[6] & 0x3f);
    mmc_bankrom(8, 0xa000, txs_bank[7] & 0x3f);
    mmc_bankrom(8, 0xc000 ^ swap, -2);
}

static void txs_write(uint32 address, uint8 value)
{
    switch (address & 0xe001) {
    case 0x8000:
        reg8000 = value;
        txs_map_banks();
        break;
    case 0x8001:
        txs_bank[reg8000 & 7] = value;
        txs_map_banks();
        break;
    case 0xa000:
        break;
    default:
        map_write(address, value);
        break;
    }
}

static void txs_init(rom_t *cart)
{
    static const uint8 initial[] = {0, 2, 4, 5, 6, 7, 0, 1};
    map_init(cart);
    memcpy(txs_bank, initial, sizeof txs_bank);
    txs_map_banks();
}

mapintf_t map118_intf = {
    .number = 118, .name = "MMC3 TxSROM", .init = txs_init, .hblank = map_hblank,
    .mem_write = {{0x8000, 0xffff, txs_write}},
};

/* TQROM uses CHR bit 6 as the RAM select. The MMC3-47 instead uses
 * an outer latch to select both PRG and CHR halves. */
static uint8 variant_bank[8], outer_bank;
static bool outer_enabled;

static void variant_sync(void)
{
    bool tqrom = nes_getptr()->cart->mapper_number == 119;
    unsigned half = reg8000 & 0x80 ? 4 : 0;
    for (unsigned page = 0; page < 8; page++) {
        unsigned slot = page ^ half;
        unsigned bank = slot < 4 ? (variant_bank[slot >> 1] & 0xfe) | (slot & 1) :
            variant_bank[slot - 2];
        if (tqrom) {
            if (bank & 0x40)
                mmc_bankchr(1, page * 0x400, bank & 7, CHR_RAM);
            else
                mmc_bankchr(1, page * 0x400, bank & 0x3f, CHR_ROM);
        } else {
            mmc_bankvrom(1, page * 0x400, (bank & 127) | (outer_bank << 7));
        }
    }

    unsigned swap = reg8000 & 0x40 ? 0x4000 : 0;
    unsigned mask = tqrom ? 63 : 15;
    unsigned outer = outer_bank << 4;
    mmc_bankrom(8, 0x8000 ^ swap, (variant_bank[6] & mask) | outer);
    mmc_bankrom(8, 0xa000, (variant_bank[7] & mask) | outer);
    mmc_bankrom(8, 0xc000 ^ swap, tqrom ? -2 : (int)(outer | 14));
    mmc_bankrom(8, 0xe000, tqrom ? -1 : (int)(outer | 15));
}

static void variant_write(uint32 address, uint8 value)
{
    if (address < 0x8000) {
        if (outer_enabled) {
            outer_bank = value & 1;
            variant_sync();
        }
        return;
    }
    switch (address & 0xe001) {
    case 0x8000:
        reg8000 = value;
        variant_sync();
        break;
    case 0x8001:
        variant_bank[reg8000 & 7] = value;
        variant_sync();
        break;
    case 0xa001:
        outer_enabled = (value & 0xc0) == 0x80;
        break;
    default:
        map_write(address, value);
        break;
    }
}

static void variant_init(rom_t *cart)
{
    static const uint8 initial[] = {0, 2, 4, 5, 6, 7, 0, 1};
    map_init(cart);
    memcpy(variant_bank, initial, sizeof variant_bank);
    outer_bank = 0;
    outer_enabled = false;
    variant_sync();
}

mapintf_t map47_intf = {
    .number = 47, .name = "MMC3 multicart", .init = variant_init, .hblank = map_hblank,
    .mem_write = {{0x6000, 0xffff, variant_write}},
};


mapintf_t map74_intf =
{
    .number     = 74,
    .name       = "MMC3-Alt",
    .init       = map_init,
    .vblank     = NULL,
    .hblank     = map_hblank,
    .get_state  = map_getstate,
    .set_state  = map_setstate,
    .mem_read   = {},
    .mem_write  = {
        { 0x8000, 0xFFFF, map_write }
    },
};


mapintf_t map119_intf = {
    .number = 119, .name = "MMC3 TQROM", .init = variant_init, .hblank = map_hblank,
    .mem_write = {{0x8000, 0xffff, variant_write}},
};

mapintf_t map176_intf =
{
    .number     = 176,
    .name       = "MMC3-Alt",
    .init       = map_init,
    .vblank     = NULL,
    .hblank     = map_hblank,
    .get_state  = map_getstate,
    .set_state  = map_setstate,
    .mem_read   = {},
    .mem_write  = {
        { 0x8000, 0xFFFF, map_write }
    },
};


mapintf_t map191_intf =
{
    .number     = 191,
    .name       = "MMC3-Alt",
    .init       = map_init,
    .vblank     = NULL,
    .hblank     = map_hblank,
    .get_state  = map_getstate,
    .set_state  = map_setstate,
    .mem_read   = {},
    .mem_write  = {
        { 0x8000, 0xFFFF, map_write }
    },
};


mapintf_t map192_intf =
{
    .number     = 192,
    .name       = "MMC3-Alt",
    .init       = map_init,
    .vblank     = NULL,
    .hblank     = map_hblank,
    .get_state  = map_getstate,
    .set_state  = map_setstate,
    .mem_read   = {},
    .mem_write  = {
        { 0x8000, 0xFFFF, map_write }
    },
};


mapintf_t map194_intf =
{
    .number     = 194,
    .name       = "MMC3-Alt",
    .init       = map_init,
    .vblank     = NULL,
    .hblank     = map_hblank,
    .get_state  = map_getstate,
    .set_state  = map_setstate,
    .mem_read   = {},
    .mem_write  = {
        { 0x8000, 0xFFFF, map_write }
    },
};


mapintf_t map195_intf =
{
    .number     = 195,
    .name       = "MMC3-Alt",
    .init       = map_init,
    .vblank     = NULL,
    .hblank     = map_hblank,
    .get_state  = map_getstate,
    .set_state  = map_setstate,
    .mem_read   = {},
    .mem_write  = {
        { 0x8000, 0xFFFF, map_write }
    },
};

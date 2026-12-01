/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "nes/nes.h"

/* The accumulator and output latch are separate. A write to the PRG space
 * commits the banks, while the low-address registers manipulate the accumulator. */
static struct {
    uint8 accumulator, staged, high, mask;
    unsigned mapper;
    bool increment, invert;
} txc;

static uint8 swap_wire_order(uint8 value)
{
    return (value << 2) | (value >> 6);
}

static uint8 txc_read(uint32 address)
{
    if ((address & 0x103) != 0x100)
        return 0xff;
    uint8 value = (txc.accumulator & txc.mask) | ((txc.high ^ (txc.invert ? 0xff : 0)) & ~txc.mask);
    if (txc.mapper == 147)
        return swap_wire_order(value);
    unsigned mask = txc.mapper == 132 ? 15 : 63;
    return value | ~mask;
}

static void txc_write(uint32 address, uint8 value)
{
    if (address >= 0x8000) {
        unsigned contents = (txc.accumulator & 15) | txc.high;
        if (txc.mapper == 132) {
            mmc_bankrom(32, 0x8000, (contents >> 2) & 1);
            mmc_bankvrom(8, 0, contents & 3);
        } else if (txc.mapper == 147) {
            mmc_bankrom(32, 0x8000, ((contents >> 4) & 2) | (contents & 1));
            mmc_bankvrom(8, 0, (contents >> 1) & 15);
        } else {
            mmc_bankvrom(8, 0, contents);
        }
        return;
    }
    if (txc.mapper == 147)
        value = (value >> 2) | (value << 6);
    else
        value &= txc.mapper == 132 ? 15 : 63;
    switch (address & 0xe103) {
    case 0x4100:
        if (txc.increment)
            txc.accumulator++;
        else
            txc.accumulator = ((txc.accumulator & ~txc.mask) | txc.staged) ^ (txc.invert ? 0xff : 0);
        break;
    case 0x4101: txc.invert = (value & 1) != 0; break;
    case 0x4102:
        txc.staged = value & txc.mask;
        txc.high = value & ~txc.mask;
        break;
    case 0x4103: txc.increment = (value & 1) != 0; break;
    }
}

static void txc_init(rom_t *cart)
{
    memset(&txc, 0, sizeof txc);
    txc.mapper = cart->mapper_number;
    txc.mask = txc.mapper == 132 ? 7 : 15;
    txc.invert = txc.mapper != 132;
    mmc_bankrom(32, 0x8000, 0);
    mmc_bankvrom(8, 0, 0);
}

#define TXC(id) \
    mapintf_t map##id##_intf = { .number = id, .name = "TXC latch", .init = txc_init, \
        .mem_read = {{0x4020, 0x5fff, txc_read}}, \
        .mem_write = {{0x4020, 0x5fff, txc_write}, {0x8000, 0xffff, txc_write}} }

TXC(132);
TXC(136);
TXC(147);

/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "nes/nes.h"

static uint32 irq_time;
static uint16 irq_counter;
static bool enabled, low_byte;

static void sync_irq(void)
{
    uint32 now = nes6502_getcycles();
    unsigned elapsed = now - irq_time;
    irq_time = now;
    if (!enabled)
        return;
    if (elapsed > irq_counter) {
        irq_counter = 0xffff;
        enabled = false;
        nes6502_mapper_irq(true);
    } else {
        irq_counter -= (uint16)elapsed;
    }
}

static unsigned irq_budget(unsigned max)
{
    unsigned until = (unsigned)irq_counter + 1;
    return enabled && until < max ? until : max;
}

static void write_reg(uint32 address, uint8 value)
{
    if (!(address & 0x800))
        return;
    unsigned reg = address >> 12;
    if (reg < 12) {
        mmc_bankvrom(2, (reg - 8) * 0x800, value);
    } else if (reg == 12) {
        sync_irq();
        if (low_byte)
            irq_counter = (irq_counter & 0xff00) | value;
        else
            irq_counter = (irq_counter & 0xff) | ((uint16)value << 8);
        low_byte = !low_byte;
    } else if (reg == 13) {
        sync_irq();
        enabled = (value & 16) != 0;
        low_byte = false;
        nes6502_mapper_irq(false);
    } else if (reg == 14) {
        static const ppu_mirror_t modes[] = {
            PPU_MIRROR_VERT, PPU_MIRROR_HORI, PPU_MIRROR_SCR0, PPU_MIRROR_SCR1,
        };
        ppu_setmirroring(modes[value & 3]);
    } else {
        mmc_bankrom(16, 0x8000, value);
    }
}

static void init(rom_t *cart)
{
    (void)cart;
    irq_time = nes6502_getcycles();
    irq_counter = 0;
    enabled = low_byte = false;
}

mapintf_t map67_intf = {
    .number = 67, .name = "Sunsoft-3", .init = init,
    .cycle_budget = irq_budget, .clock = sync_irq,
    .mem_write = {{0x8000, 0xffff, write_reg}},
};

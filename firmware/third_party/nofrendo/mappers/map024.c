/* SPDX-License-Identifier: GPL-3.0-or-later
 * Konami VRC6a mapper. Register behaviour follows the NESdev VRC6 and VRC IRQ references.
 */
#include "vrc6_audio.h"

static struct {
    uint8 chr[8], mode;
    uint8 irq_latch, irq_counter;
    unsigned irq_prescaler;
    uint32 irq_time;
    bool irq_enable, irq_after_ack, irq_cycle_mode, irq_asserted;
} vrc;

static void pattern_bank(unsigned page, unsigned bank)
{
    mmc_bankchr(1, page * PPU_PAGESIZE, bank, CHR_ANY);
}

static void update_ppu(rom_t *cart)
{
    unsigned group = vrc.mode & 3;
    bool pair = (vrc.mode & 32) != 0;
    for (unsigned page = 0; page < 8; page++) {
        unsigned bank = vrc.chr[page];
        if (group == 1 || (group >= 2 && page >= 4)) {
            unsigned index = group == 1 ? page / 2 : 4 + (page - 4) / 2;
            bank = vrc.chr[index];
            if (pair)
                bank = (bank & ~1u) | (page & 1);
        }
        pattern_bank(page, bank);
    }

    static const uint8 nametable_reg[8][4] = {
        {6,6,7,7}, {4,5,6,7}, {6,7,6,7}, {6,7,6,7},
        {6,7,6,7}, {4,5,6,7}, {6,6,7,7}, {6,6,7,7},
    };
    unsigned mode = vrc.mode & 0x2f;
    const uint8 *regs = nametable_reg[vrc.mode & 7];
    bool rom = (vrc.mode & 16) != 0 && cart->chr_rom_banks > 0;
    nes_getptr()->ppu->nametable_rom = rom;
    for (unsigned page = 0; page < 4; page++) {
        unsigned bank = vrc.chr[regs[page]], a10 = bank & 1;
        bool force_a10 = true;
        if (mode == 0x20 || mode == 0x27) {
            bank = vrc.chr[6 + page / 2];
            a10 = page & 1;
        } else if (mode == 0x23 || mode == 0x24) {
            bank = vrc.chr[6 + (page & 1)];
            a10 = page >> 1;
        } else if (mode == 0x28 || mode == 0x2f) {
            bank = vrc.chr[6 + page / 2];
            a10 = 0;
        } else if (mode == 0x2b || mode == 0x2c) {
            bank = vrc.chr[6 + (page & 1)];
            a10 = 1;
        } else {
            force_a10 = false;
        }
        if (rom) {
            if (force_a10)
                bank = (bank & ~1u) | a10;
            mmc_bankchr(1, 0x2000 + page * PPU_PAGESIZE, bank, CHR_ROM);
        } else {
            ppu_setnametable((uint8)page, (uint8)a10);
        }
    }
}

static void irq_sync(void)
{
    uint32 now = nes6502_getcycles();
    unsigned delta = now - vrc.irq_time;
    vrc.irq_time = now;
    if (!vrc.irq_enable)
        return;
    if (!vrc.irq_cycle_mode) {
        unsigned dots = vrc.irq_prescaler + delta * 3;
        delta = dots / 341;
        vrc.irq_prescaler = dots % 341;
    }
    if (delta >= 256u - vrc.irq_counter) {
        delta -= 256u - vrc.irq_counter;
        vrc.irq_counter = (uint8)(vrc.irq_latch + delta % (256u - vrc.irq_latch));
        vrc.irq_asserted = true;
    } else {
        vrc.irq_counter += (uint8)delta;
    }
    nes6502_mapper_irq(vrc.irq_asserted);
}

/* Let the scheduler stop at an imminent assertion, at instruction granularity. */
static unsigned irq_budget(unsigned max)
{
    if (!vrc.irq_enable || vrc.irq_asserted)
        return max;
    unsigned until = 256u - vrc.irq_counter;
    if (!vrc.irq_cycle_mode)
        until = (until * 341 - vrc.irq_prescaler + 2) / 3;
    return until < max ? until : max;
}

static void set_ram_access(rom_t *cart)
{
    if (vrc.mode & 128) {
        mmc_bankprg(8, 0x6000, 0, PRG_RAM);
    } else {
        for (unsigned page = 0x6000 >> MEM_PAGESHIFT; page < 0x8000 >> MEM_PAGESHIFT; page++)
            mem_setpage(page, MEM_PAGE_NOT_MAPPED);
    }
}

static void write_register(uint32 address, uint8 value)
{
    unsigned reg = address & 0xf003;
    rom_t *cart = nes_getptr()->cart;
    switch (reg >> 12) {
    case 8:
        mmc_bankrom(16, 0x8000, value & 15);
        break;
    case 9:
    case 10:
    case 11:
        if (reg == 0xb003) {
            vrc.mode = value;
            update_ppu(cart);
            set_ram_access(cart);
        } else if (reg != 0xa003) {
            vrc6_audio_write((uint16)reg, value);
        }
        break;
    case 12:
        mmc_bankrom(8, 0xc000, value & 31);
        break;
    case 13:
    case 14:
        vrc.chr[(reg & 3) + (reg >= 0xe000 ? 4 : 0)] = value;
        update_ppu(cart);
        break;
    case 15:
        irq_sync();
        if (reg == 0xf000) {
            vrc.irq_latch = value;
        } else if (reg == 0xf001 || reg == 0xf002) {
            vrc.irq_asserted = false;
            nes6502_mapper_irq(false);
            if (reg == 0xf001) {
                vrc.irq_enable = (value & 2) != 0;
                vrc.irq_after_ack = (value & 1) != 0;
                vrc.irq_cycle_mode = (value & 4) != 0;
                if (vrc.irq_enable) {
                    vrc.irq_counter = vrc.irq_latch;
                    vrc.irq_prescaler = 0;
                }
            } else {
                vrc.irq_enable = vrc.irq_after_ack;
            }
        }
        break;
    }
}

static void init(rom_t *cart)
{
    memset(&vrc, 0, sizeof vrc);
    vrc.irq_time = nes6502_getcycles();
    mmc_bankrom(16, 0x8000, 0);
    mmc_bankrom(8, 0xc000, 0);
    mmc_bankrom(8, 0xe000, -1);
    update_ppu(cart);
    set_ram_access(cart);
    vrc6_audio_attach();
}

mapintf_t map24_intf = {
    .number = 24,
    .name = "Konami VRC6a",
    .init = init,
    .cycle_budget = irq_budget,
    .clock = irq_sync,
    .mem_write = {{0x8000, 0xffff, write_register}},
};

/* VRC6b swaps the low two register-select pins. */
static void write_register_b(uint32 address, uint8 value)
{
    write_register((address & ~3u) | ((address & 1) << 1) | ((address & 2) >> 1), value);
}

mapintf_t map26_intf = {
    .number = 26,
    .name = "Konami VRC6b",
    .init = init,
    .cycle_budget = irq_budget,
    .clock = irq_sync,
    .mem_write = {{0x8000, 0xffff, write_register_b}},
};
